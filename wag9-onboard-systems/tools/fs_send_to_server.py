"""Передатчик в станцию неисправностей WAG-9: манометры, лампы E-70, пантографы.

Заменяет симулятор: раз в 100 мс шлёт TrainSimToFaultStationMessage
с FaultStationIncomingMessage внутри. Давление в кгс/см², шкала 0..10.
Лампа: on или off, цвет у каждой свой и задан в окне станции.
Пантограф: up или down.

    python tools/fs_send_to_server.py
    python tools/fs_send_to_server.py --ccb 5 --e70 3.5 --psu-normal on
    python tools/fs_send_to_server.py --pantograph-1 up
    python tools/fs_send_to_server.py --sweep

Без аргументов открывается окно. В окне тестер ещё и отвечает на нажатия,
как симулятор: читает исходящие пакеты станции, и когда растёт счётчик
нажатий, ставит контактору «замкнут», снимает OCR «сработало», а Reset
пожарного блока гасит Alarm Smoke 1 и 2. Галочкой внизу это выключается.
Справа автоматы четырёх шкафов: галочка «слать» над шкафом, галочка у автомата — «включён».
Под автоматами SB1 — переключатели 152, 154, 160, 237, SIMULATION и лампа CONFIGURATION. --sweep качает обе стрелки, зажигает
лампы по очереди и поднимает-опускает пантографы. Окно wag9_fs должно быть уже запущено. Приёмник
fs_receive_from_server.py можно держать открытым одновременно: станция
отвечает первому клиенту, а пакеты принимает от всех.
"""

import argparse
import math
import struct
import sys
import threading
import time
import tkinter as tk
from tkinter import ttk

from fs_receive_from_server import ADDRESS, PeerTimeout, ZmtpClient, unwrap

PERIOD_S = 0.1
MAX_PRESSURE = 10.0
SWEEP_PERIOD_S = 10.0
LAMP_PERIOD_S = 1.0
PANTOGRAPH_PERIOD_S = 3.0

# Номер поля в FaultStationIncomingMessage, имя ключа, подпись.
GAUGES = (
    (1, "ccb", "CCB"),
    (2, "e70", "E-70"),
)
LEDS = (
    (3, "processor_fault", "PROCESSOR FAULT"),
    (4, "system_fault", "SYSTEM FAULT"),
    (5, "psu_normal", "PSU NORMAL"),
)
PANTOGRAPHS = (
    (6, "pantograph_1", "Пантограф 1"),
    (7, "pantograph_2", "Пантограф 2"),
)
# SB1 relays and contactors: field number, key, caption, checkbox text, default.
# A tripped relay shows a red plate; an open contactor pops its button out.
SB1_STATES = (
    (8, "relay_control_electronics_off_tripped", "SB1 RELAY CONTROL ELECTRONICS OFF", "сработало", False),
    (9, "relay_time_delay_vcb_tripped", "SB1 RELAY TIME DELAY VCB", "сработало", False),
    (10, "power_supply_cab_contactor_closed", "SB1 POWER SUPPLY CAB CONTACTOR", "замкнут", True),
    (11, "auxiliary_contactor_vcb_closed", "SB1 AUXILIARY CONTACTOR VCB", "замкнут", True),
    (12, "ocr_tripped", "SB1 78 OCR", "сработало", True),
    (18, "sb2_contactor_130_1_closed", "SB2 CONTACTOR 130.1", "замкнут", True),
    (19, "sb2_contactor_211_closed", "SB2 CONTACTOR 211", "замкнут", True),
    (20, "sb2_contactor_126_6_closed", "SB2 CONTACTOR 126.6", "замкнут", True),
    (21, "sb2_contactor_126_7_2_closed", "SB2 CONTACTOR 126.7/2", "замкнут", True),
    (22, "fire_in_operation", "FIRE: IN OPERATION (зелёная)", "горит", False),
    (23, "fire_fault", "FIRE: FAULT (жёлтая)", "горит", False),
    (24, "fire_alarm_smoke_1", "FIRE: ALARM SMOKE 1 (красная)", "горит", False),
    (25, "fire_alarm_smoke_2", "FIRE: ALARM SMOKE 2 (красная)", "горит", False),
)
# Blowers: field number, key, caption. The value is BlowerState: index in BLOWER_STATES.
BLOWERS = (
    (13, "traction_motor_blower_1", "TMB-1 (левый вид)"),
    (14, "traction_motor_blower_2", "TMB-2 (правый вид)"),
    (15, "machine_room_blower_1", "MRB-1 (правый вид)"),
    (16, "machine_room_blower_2", "MRB-2 (левый вид)"),
)
BLOWER_STATES = ("power_off", "working", "failure")
VCB_FAILURE_FIELD = 17
# SB1 selectors: field number, key, the values in enum order. Sent with the SB1 breakers.
SB1_SELECTORS = (
    (80, "sb1_failure_mode_operation", ('O', 'I')),
    (81, "sb1_bogie_cut_out", ('NORM', 'I', 'I+II', 'II')),
    (82, "sb1_configuration_switch", ('I', 'O')),
    (83, "sb1_vigilance_device_cut_off", ('I', 'O')),
)
# SB1 switches with two positions: field number, key, checkbox text.
SB1_SWITCHES = (
    (84, "sb1_simulation", "simulation"),
    (85, "sb1_configuration_button", "configuration: лампа"),
)
# Circuit breakers by cabinet: caption, then (field number, key = the breaker name in the station).
BREAKERS = (
    ("SB1", (
        (26, "sb1_drivers_cab"),
        (27, "sb1_panto_vcb_control"),
        (28, "sb1_24v_48v_power_supply"),
        (29, "sb1_lighting_front"),
        (30, "sb1_electronics_traction_converter_1"),
        (31, "sb1_power_supply_gate_units"),
        (32, "sb1_monitoring"),
        (33, "sb1_electronics_aux_converter_1"),
        (34, "sb1_central_electronics_1"),
        (35, "sb1_central_electronics_2"),
        (36, "sb1_speed_sensor"),
    )),
    ("HB1", (
        (37, "hb1_transformer_oil_pump"),
        (38, "hb1_converter_oil_pump"),
        (39, "hb1_main_compressor"),
        (40, "hb1_traction_motor_blower"),
        (41, "hb1_scavenge_blower_tm"),
        (42, "hb1_vent_oil_cooler"),
        (43, "hb1_mrb1"),
        (44, "hb1_scavenge_blower_mr"),
        (45, "hb1_cab_ventilation"),
        (46, "hb1_cab_heater"),
        (47, "hb1_crew_fan"),
    )),
    ("SB2", (
        (48, "sb2_auxiliary_compressor"),
        (49, "sb2_drivers_cab"),
        (50, "sb2_lighting_machine_room"),
        (51, "sb2_power_supply_gate_units"),
        (52, "sb2_commissioning_1"),
        (53, "sb2_vigilance_control"),
        (54, "sb2_pneumatic_panel"),
        (55, "sb2_commissioning_2"),
        (56, "sb2_24v_48v_power_supply"),
        (57, "sb2_marker_lights"),
        (58, "sb2_lighting_front"),
        (59, "sb2_electronics_traction_converter_2"),
        (60, "sb2_monitoring"),
        (61, "sb2_electronics_aux_converter_2"),
        (62, "sb2_electronics_aux_converter_3"),
        (63, "sb2_central_electronics_2"),
        (64, "sb2_central_electronics_3"),
        (65, "sb2_memotel_speedometer"),
        (66, "sb2_aux_contactor"),
        (67, "sb2_power_supply_air_dryer"),
        (68, "sb2_mcb_for_air_dryer"),
        (69, "sb2_output_battery_charger"),
        (70, "sb2_control_circuit_locomotive"),
    )),
    ("HB2", (
        (71, "hb2_transformer_oil_pump"),
        (72, "hb2_converter_oil_pump"),
        (73, "hb2_main_compressor"),
        (74, "hb2_traction_motor_blower"),
        (75, "hb2_scavenge_blower_tm"),
        (76, "hb2_vent_oil_cooler"),
        (77, "hb2_m_c_room_blower"),
        (78, "hb2_scavenge_blower_mr"),
        (79, "hb2_circuit_breaker_for_cab_ac"),
    )),
)
# What the simulator does when a press counter in the station's outgoing packet grows:
# group, counter, then the SB1_STATES keys and the values to put there.
REACTIONS = (
    ("sb1", "sb1_power_supply_cab_contactor", (("power_supply_cab_contactor_closed", True),)),
    ("sb1", "sb1_auxiliary_contactor_vcb", (("auxiliary_contactor_vcb_closed", True),)),
    ("sb1", "sb1_ocr", (("ocr_tripped", False),)),
    ("sb2", "sb2_contactor_130_1", (("sb2_contactor_130_1_closed", True),)),
    ("sb2", "sb2_contactor_211", (("sb2_contactor_211_closed", True),)),
    ("sb2", "sb2_contactor_126_6", (("sb2_contactor_126_6_closed", True),)),
    ("sb2", "sb2_contactor_126_7_2", (("sb2_contactor_126_7_2_closed", True),)),
    ("sb2", "sb2_fire_detection_reset", (("fire_alarm_smoke_1", False), ("fire_alarm_smoke_2", False))),
)
LAMP_STATES = ("off", "on")
POSITIONS = ("down", "up")


def encode_varint(value):
    out = bytearray()
    while True:
        byte = value & 0x7F
        value >>= 7
        if value:
            out.append(byte | 0x80)
        else:
            out.append(byte)
            return bytes(out)


def encode_bytes(number, payload):
    return encode_varint(number << 3 | 2) + encode_varint(len(payload)) + payload


def encode_double(number, value):
    return encode_varint(number << 3 | 1) + struct.pack("<d", value)


def encode_bool(number, value):
    return encode_varint(number << 3) + encode_varint(int(value))


def build_packet(state):
    """state: ключ из GAUGES/LEDS/PANTOGRAPHS -> значение. None или нет ключа — поле не шлём.

    Поля идут по возрастанию номера, как их пишет C++ у симулятора: тогда байты
    полного пакета стоят на тех же местах, что в карте из USER_DOC.md.
    """
    fields = {}
    for number, key, _ in GAUGES:
        if state.get(key) is not None:
            fields[number] = encode_double(number, state[key])
    for number, key, _ in LEDS + PANTOGRAPHS:
        if state.get(key) is not None:
            fields[number] = encode_bool(number, state[key])
    for number, key, _, _, _ in SB1_STATES:
        if state.get(key) is not None:
            fields[number] = encode_bool(number, state[key])
    for number, key, _ in BLOWERS:
        if state.get(key) is not None:
            fields[number] = encode_bool(number, state[key])     # enum and bool are both varints
    if state.get("vcb_failure") is not None:
        fields[VCB_FAILURE_FIELD] = encode_bool(VCB_FAILURE_FIELD, state["vcb_failure"])
    for _, breakers in BREAKERS:
        for number, key in breakers:
            if state.get(key) is not None:
                fields[number] = encode_bool(number, state[key])
    for number, key, _ in SB1_SELECTORS + SB1_SWITCHES:
        if state.get(key) is not None:
            fields[number] = encode_bool(number, state[key])     # enum and bool are both varints
    incoming = b"".join(fields[number] for number in sorted(fields))
    return encode_bytes(1, b"WAG9") + encode_bytes(2, incoming)


def sweep_pressure(started):
    phase = (time.monotonic() - started) / SWEEP_PERIOD_S * 2 * math.pi
    return MAX_PRESSURE / 2 * (1 - math.cos(phase))


def cycle_lamp(started, offset):
    """Лампы зажигаются по очереди, по одной на LAMP_PERIOD_S."""
    step = int((time.monotonic() - started) / LAMP_PERIOD_S)
    return step % len(LEDS) == offset


def cycle_pantograph(started, offset):
    """Пантографы поднимаются и опускаются по очереди, каждые PANTOGRAPH_PERIOD_S."""
    step = int((time.monotonic() - started) / PANTOGRAPH_PERIOD_S)
    return (step + offset) % 2 == 1


def pressed_counters(previous, state):
    """Счётчики нажатий из исходящего пакета станции, которые выросли с прошлого пакета.

    previous и результат — словари (group, counter) -> число. Первый пакет только
    запоминается: нажатия до запуска тестера не в счёт.
    """
    current = {}
    for group, counter, _ in REACTIONS:
        current[(group, counter)] = state.get(group, {}).get(counter, 0)
    if previous is None:
        return current, []
    grown = [key for key, count in current.items() if count > previous.get(key, 0)]
    return current, grown


def run_sender(address, values, stop, on_status, on_outgoing=None):
    """values() -> словарь для build_packet на каждом такте.
    on_outgoing(state) получает каждый исходящий пакет станции, разобранный как в приёмнике."""
    client = ZmtpClient()
    try:
        client.connect(address, timeout=0.02)
    except (ConnectionError, OSError, PeerTimeout) as error:
        raise RuntimeError(f"окно wag9_fs не слушает {address}") from error

    on_status(f"шлю в {address}")
    try:
        next_at = time.monotonic()
        while not stop.is_set():
            now = time.monotonic()
            if now >= next_at:
                client.send(build_packet(values()))
                next_at = now + PERIOD_S
            # Исходящие пакеты станции надо вычитывать в любом случае:
            # иначе не дойдут PING и забьётся буфер.
            try:
                frame = client.recv()
            except PeerTimeout:
                continue
            if on_outgoing is not None:
                _, state = unwrap(frame)
                on_outgoing(state)
    except (ConnectionError, OSError) as error:
        raise RuntimeError(f"связь со станцией потеряна: {error}") from error
    finally:
        client.close()


class SenderWindow:
    def __init__(self, address):
        self._address = address
        self._stop = threading.Event()
        self._started = time.monotonic()
        self._lock = threading.Lock()
        self._current = {}
        self._counters = None       # only the sender thread touches it

        self._root = tk.Tk()
        self._root.title("WAG-9 FS: в станцию")
        self._root.resizable(False, False)
        self._status = tk.StringVar(value=f"подключаюсь к {address}")
        ttk.Label(self._root, textvariable=self._status, padding=(8, 6)).grid(
            row=0, column=0, columnspan=4, sticky=tk.W)

        row = 1
        self._gauges = {}
        for _, key, title in GAUGES:
            enabled = tk.BooleanVar(value=True)
            value = tk.DoubleVar(value=0.0)
            text = tk.StringVar(value="0.0")
            ttk.Checkbutton(self._root, text=title, variable=enabled).grid(
                row=row, column=0, padx=8, sticky=tk.W)
            ttk.Scale(self._root, from_=0, to=MAX_PRESSURE, variable=value, length=320,
                      command=lambda _, v=value, t=text: t.set(f"{v.get():.1f}")).grid(
                row=row, column=1, padx=4, pady=4)
            ttk.Label(self._root, textvariable=text, width=5, anchor=tk.E).grid(row=row, column=2)
            ttk.Label(self._root, text="кгс/см²").grid(row=row, column=3, padx=(2, 8))
            self._gauges[key] = (enabled, value, text)
            row += 1

        ttk.Separator(self._root).grid(row=row, column=0, columnspan=4, sticky=tk.EW, pady=4)
        row += 1

        self._leds = {}
        for _, key, title in LEDS:
            enabled = tk.BooleanVar(value=True)
            lit = tk.BooleanVar(value=False)
            ttk.Checkbutton(self._root, text=title, variable=enabled).grid(
                row=row, column=0, padx=8, sticky=tk.W)
            ttk.Checkbutton(self._root, text="горит", variable=lit).grid(
                row=row, column=1, padx=4, pady=2, sticky=tk.W)
            self._leds[key] = (enabled, lit)
            row += 1

        ttk.Separator(self._root).grid(row=row, column=0, columnspan=4, sticky=tk.EW, pady=4)
        row += 1

        self._pantographs = {}
        for _, key, title in PANTOGRAPHS:
            enabled = tk.BooleanVar(value=True)
            raised = tk.BooleanVar(value=False)
            ttk.Checkbutton(self._root, text=title, variable=enabled).grid(
                row=row, column=0, padx=8, sticky=tk.W)
            ttk.Checkbutton(self._root, text="поднят", variable=raised).grid(
                row=row, column=1, padx=4, pady=2, sticky=tk.W)
            self._pantographs[key] = (enabled, raised)
            row += 1

        ttk.Separator(self._root).grid(row=row, column=0, columnspan=4, sticky=tk.EW, pady=4)
        row += 1

        self._sb1 = {}
        for _, key, title, text, default in SB1_STATES:
            enabled = tk.BooleanVar(value=True)
            value = tk.BooleanVar(value=default)
            ttk.Checkbutton(self._root, text=title, variable=enabled).grid(
                row=row, column=0, padx=8, sticky=tk.W)
            ttk.Checkbutton(self._root, text=text, variable=value).grid(
                row=row, column=1, padx=4, pady=2, sticky=tk.W)
            self._sb1[key] = (enabled, value)
            row += 1

        ttk.Separator(self._root).grid(row=row, column=0, columnspan=4, sticky=tk.EW, pady=4)
        row += 1

        self._blowers = {}
        for _, key, title in BLOWERS:
            enabled = tk.BooleanVar(value=True)
            blower = tk.StringVar(value="power_off")
            ttk.Checkbutton(self._root, text=title, variable=enabled).grid(
                row=row, column=0, padx=8, sticky=tk.W)
            ttk.Combobox(self._root, textvariable=blower, values=BLOWER_STATES, state="readonly",
                         width=10).grid(row=row, column=1, padx=4, pady=2, sticky=tk.W)
            self._blowers[key] = (enabled, blower)
            row += 1

        self._vcb_enabled = tk.BooleanVar(value=True)
        self._vcb_failure = tk.BooleanVar(value=False)
        ttk.Checkbutton(self._root, text="VCB", variable=self._vcb_enabled).grid(
            row=row, column=0, padx=8, sticky=tk.W)
        ttk.Checkbutton(self._root, text="ошибка", variable=self._vcb_failure).grid(
            row=row, column=1, padx=4, pady=2, sticky=tk.W)
        row += 1

        self._sweep = tk.BooleanVar(value=False)
        ttk.Checkbutton(self._root,
                        text=f"качать стрелки 0..{MAX_PRESSURE:g} за {SWEEP_PERIOD_S:g} с",
                        variable=self._sweep).grid(row=row, column=0, columnspan=4, padx=8,
                                                   pady=(6, 0), sticky=tk.W)
        row += 1
        self._cycle = tk.BooleanVar(value=False)
        ttk.Checkbutton(self._root, text=f"зажигать лампы по очереди раз в {LAMP_PERIOD_S:g} с",
                        variable=self._cycle).grid(row=row, column=0, columnspan=4, padx=8,
                                                   sticky=tk.W)
        row += 1
        self._toggle = tk.BooleanVar(value=False)
        ttk.Checkbutton(self._root,
                        text=f"поднимать и опускать пантографы раз в {PANTOGRAPH_PERIOD_S:g} с",
                        variable=self._toggle).grid(row=row, column=0, columnspan=4, padx=8,
                                                    sticky=tk.W)
        row += 1
        self._simulate = tk.BooleanVar(value=True)
        ttk.Checkbutton(self._root,
                        text="отвечать на нажатия как симулятор (контакторы, OCR, Reset пожарного блока)",
                        variable=self._simulate).grid(row=row, column=0, columnspan=4, padx=8,
                                                      pady=(0, 8), sticky=tk.W)

        # Breakers sit to the right, one column per cabinet. The station moves a breaker only
        # when the value sent changes, so a click in wag9_fs stays until a box here is changed.
        breakers = ttk.Frame(self._root)
        breakers.grid(row=0, column=4, rowspan=row + 1, padx=8, pady=6, sticky=tk.N)
        self._breakers = {}
        for column, (title, cabinet) in enumerate(BREAKERS):
            box = ttk.LabelFrame(breakers, text=title, padding=4)
            box.grid(row=0, column=column, padx=4, sticky=tk.N)
            enabled = tk.BooleanVar(value=True)
            ttk.Checkbutton(box, text="слать", variable=enabled).grid(row=0, column=0, sticky=tk.W)
            for line, (_, key) in enumerate(cabinet, start=1):
                value = tk.BooleanVar(value=False)
                ttk.Checkbutton(box, text=key.split("_", 1)[1], variable=value).grid(
                    row=line, column=0, sticky=tk.W)
                self._breakers[key] = (enabled, value)
            if title == "SB1":
                line = len(cabinet) + 1
                self._sb1_selectors = {}
                for _, key, names in SB1_SELECTORS:
                    value = tk.StringVar(value=names[0])
                    ttk.Label(box, text=key.split("_", 1)[1]).grid(row=line, column=0, pady=(4, 0), sticky=tk.W)
                    ttk.Combobox(box, textvariable=value, values=names, state="readonly", width=8).grid(
                        row=line + 1, column=0, sticky=tk.W)
                    self._sb1_selectors[key] = (enabled, value, names)
                    line += 2
                for _, key, text in SB1_SWITCHES:
                    value = tk.BooleanVar(value=False)
                    ttk.Checkbutton(box, text=text, variable=value).grid(row=line, column=0, sticky=tk.W)
                    self._breakers[key] = (enabled, value)
                    line += 1

        self._root.protocol("WM_DELETE_WINDOW", self._close)
        threading.Thread(target=self._send, name="fs-sender", daemon=True).start()
        self._root.after(int(PERIOD_S * 1000), self._tick)

    def _tick(self):
        state = {}
        pressure = sweep_pressure(self._started) if self._sweep.get() else None
        for key, (enabled, value, text) in self._gauges.items():
            if pressure is not None:
                value.set(pressure)
                text.set(f"{pressure:.1f}")
            state[key] = value.get() if enabled.get() else None

        for offset, (key, (enabled, lit)) in enumerate(self._leds.items()):
            if self._cycle.get():
                lit.set(cycle_lamp(self._started, offset))
            state[key] = lit.get() if enabled.get() else None

        for offset, (key, (enabled, raised)) in enumerate(self._pantographs.items()):
            if self._toggle.get():
                raised.set(cycle_pantograph(self._started, offset))
            state[key] = raised.get() if enabled.get() else None

        for key, (enabled, value) in self._sb1.items():
            state[key] = value.get() if enabled.get() else None

        for key, (enabled, blower) in self._blowers.items():
            state[key] = BLOWER_STATES.index(blower.get()) if enabled.get() else None
        state["vcb_failure"] = self._vcb_failure.get() if self._vcb_enabled.get() else None

        for key, (enabled, value) in self._breakers.items():
            state[key] = value.get() if enabled.get() else None
        for key, (enabled, value, names) in self._sb1_selectors.items():
            state[key] = names.index(value.get()) if enabled.get() else None

        with self._lock:
            self._current = state
        if not self._stop.is_set():
            self._root.after(int(PERIOD_S * 1000), self._tick)

    def _values(self):
        with self._lock:
            return dict(self._current)

    def _on_outgoing(self, state):
        """Поток передатчика: выросший счётчик нажатий -> правка галочек в окне."""
        self._counters, grown = pressed_counters(self._counters, state)
        if grown:
            self._root.after(0, self._react, grown)

    def _react(self, grown):
        if not self._simulate.get():
            return
        for group, counter, changes in REACTIONS:
            if (group, counter) in grown:
                for key, value in changes:
                    self._sb1[key][1].set(value)

    def _send(self):
        try:
            run_sender(self._address, self._values, self._stop, self._set_status, self._on_outgoing)
        except RuntimeError as error:
            self._set_status(str(error))

    def _set_status(self, text):
        self._root.after(0, self._status.set, text)

    def _close(self):
        self._stop.set()
        self._root.destroy()

    def run(self):
        self._root.mainloop()


def main():
    parser = argparse.ArgumentParser(description="Передатчик манометров, ламп и пантографов в WAG-9 FS")
    parser.add_argument("--addr", default=ADDRESS)
    parser.add_argument("--ccb", type=float, help="давление CCB, кгс/см²")
    parser.add_argument("--e70", type=float, help="давление E-70, кгс/см²")
    for _, key, title in LEDS:
        parser.add_argument("--" + key.replace("_", "-"), choices=LAMP_STATES, help=f"лампа {title}")
    for _, key, title in PANTOGRAPHS:
        parser.add_argument("--" + key.replace("_", "-"), choices=POSITIONS, help=title)
    parser.add_argument("--sweep", action="store_true",
                        help="без окна: качать стрелки, зажигать лампы по очереди, двигать пантографы")
    args = parser.parse_args()

    fixed = {"ccb": args.ccb, "e70": args.e70}
    for _, key, _ in LEDS:
        lamp = getattr(args, key)
        fixed[key] = None if lamp is None else lamp == "on"
    for _, key, _ in PANTOGRAPHS:
        position = getattr(args, key)
        fixed[key] = None if position is None else position == "up"

    if all(value is None for value in fixed.values()) and not args.sweep:
        SenderWindow(args.addr).run()
        return 0

    started = time.monotonic()

    def values():
        if not args.sweep:
            return fixed
        pressure = sweep_pressure(started)
        state = {"ccb": pressure, "e70": pressure}
        for offset, (_, key, _) in enumerate(LEDS):
            state[key] = cycle_lamp(started, offset)
        for offset, (_, key, _) in enumerate(PANTOGRAPHS):
            state[key] = cycle_pantograph(started, offset)
        return state

    stop = threading.Event()
    try:
        run_sender(args.addr, values, stop, lambda text: print(text, flush=True))
    except RuntimeError as error:
        print(error)
        return 1
    except KeyboardInterrupt:
        stop.set()
    return 0


if __name__ == "__main__":
    sys.exit(main())
