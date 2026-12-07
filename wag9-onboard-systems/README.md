# WAG-9 Fault Station

Окно машинного отделения электровоза WAG-9. Это программа `wag9_fs`: схема локомотива на весь экран, по которой открывают шкафы SB1, HB1, SB2, HB2 и крутят краны пневмопанели CCB или E-70.

Раз в 100 мс окно отправляет симулятору положения всех органов, которыми управляет обучаемый. Всё, что делает сам локомотив, приходит из симулятора: давление для манометров, лампы E-70, положение пантографов, состояние вентиляторов и VCB, реле и контакторы SB1. Окно показывает присланное как есть, без своей логики.

Окно фиксировано 1920×1080, без рамки Windows. Картинки лежат в ресурсах Qt и адресуются как `:/Wag9/...`.

## Сборка

Нужны 64-битный Visual Studio 2022 и уже собранные зависимости. Путь к ним передаётся как `DEPS_BUILD_DIR`.

```bat
cmake -S wag9-onboard-systems -B wag9-build -G "Visual Studio 17 2022" -A x64 -DDEPS_BUILD_DIR=C:/Neokon/RRC/3rdParty
cmake --build wag9-build --config Debug --target wag9_fs
```

Конфигураций две: `Debug` и `RelWithDebInfo`. Стартовый проект в решении — `wag9_fs`. Готовый exe: `wag9-build\Debug\wag9_fs.exe`. Рядом с ним `CopyDependencies` кладёт `Wag9.xml`, Qt-плагины и переводы. Настройки программа читает из файла рядом с exe, а не из `data\` в исходниках.

Новый `.cpp` в `src/wag9/CMakeLists.txt` требует повторного запуска CMake. Новая картинка в `res/Wag9.qrc` подхватывается обычной пересборкой.

## Каталоги

| Путь | Зачем |
| --- | --- |
| `src/wag9/` | Окно, панели, сервер |
| `src/` | Библиотека `common`: кнопки, ZMQ, имена файлов |
| `ui/Wag9Fs.ui` | Разметка главного окна |
| `res/Wag9.qrc` и `res/fs/` | Картинки, которые попадают в exe |
| `data/Wag9.xml` | Положение окна и адрес ZMQ |
| `src/neokon-shared/proto/WagWapFaultStation.proto` | Сообщения ФС, общий файл WAG-9 и WAP-7 |
| `tools/` | Тестеры на Python вместо симулятора |
| `translations/` | `app_en.ts`, `app_ru.ts`, `app_lv.ts`. Без них цель `CompileTranslations` не собирается |

`common` — статическая библиотека из виджетов в `src/`, а не отдельная папка. `neokon-shared` — общий код поездов. Логика WAG-9 там не живёт, кроме proto-файла.

## Файлы в `src/wag9/`

| Файл | Что внутри |
| --- | --- |
| `FaultStationMain.cpp` | `main`: Qt, лог, конфиг, окно |
| `Wag9Fs` | Главное окно: зоны, попапы, пантографы, тормозная система, обмен с симулятором |
| `Wag9CubiclePanel` | Шкафы SB1, HB1, SB2, HB2 |
| `Wag9PneumoPanel` | Пневмопанель CCB |
| `Wag9PneumoE70Panel` | Пневмопанель E-70 с лампами |
| `Wag9SpriteSwitch` | Орган из нескольких кадров: кран, тумблер, автомат, кнопка с лампой |
| `Wag9Needle` | Стрелка манометра |
| `Wag9StatusSprite` | Накладка поверх главного окна, только показывает состояние от симулятора: свечение вентиляторов, мерцание VCB |
| `Wag9FsServer` | ZMQ-сервер, обёртки сообщений |
| `Wag9Configuration` | Чтение `Wag9.xml` |

## Старт

`FaultStationMain.cpp` поднимает Qt, лог и окно.

```cpp
Q_INIT_RESOURCE(Wag9);

QApplication app(argc, argv);
const QString configPath = appDir.filePath(FileNames::Wag9Settings());
staticConfig = loadWag9Configuration(configPath);

Wag9Fs fs{};
fs.init(staticConfig);
fs.show();
return app.exec();
```

`Q_INIT_RESOURCE(Wag9)` требует, чтобы файл ресурсов назывался `Wag9.qrc`. Префикс внутри него — `/Wag9`, поэтому `res/fs/panto/left/01.png` открывается как `:/Wag9/fs/panto/left/01.png`.

`FileNames::Wag9Settings()` возвращает `Wag9.xml`, `FileNames::Wag9LogFileName()` — `Wag9-log.txt`. Оба файла ищутся в каталоге exe.

`Wag9Fs::init` собирает окно: зоны, пантографы, шесть попапов (две пневмопанели и четыре шкафа, все скрыты) и сервер.

`FramelessWindowHint` убирает заголовок Windows. Иначе клиентская область 1920×1080 вместе с заголовком не помещается на экран 1080 и низ картинки обрезается. Положение окна берётся из XML, размер XML не меняет.

`data/Wag9.xml`:

```xml
<FS>
    <Geometry left="0" top="0"/>
    <Debug>False</Debug>
    <TopMost>False</TopMost>
    <BrakeSystem>CCB</BrakeSystem>
    <Network>
        <BindAddr>tcp://127.0.0.1:12282</BindAddr>
    </Network>
</FS>
```

`Wag9Configuration` читает только узел `FS`: положение окна, `Debug`, `TopMost`, `BrakeSystem` и адрес. Других узлов ФС не использует.

## Главное окно

Фон — `QLabel` `background`. Картинка зависит от тормозной системы: `WAG9_FS_Background_CCB.png` или `WAG9_FS_Background_E70.png`. Поверх фона лежат прозрачные кнопки без рамки:

| Кнопки | Что делают |
| --- | --- |
| `link_PT`, `link_SB1`, `link_HB1`, `link_SB2`, `link_HB2` | Открывают попап зоны. Зона берётся из свойства `zone` |
| `pan_right_1`, `pan_left_1`, `pan_right_2`, `pan_left_2` | Только задают место рисунка пантографа, сами скрыты |
| `pneumoCcb`, `pneumoE70` | Выбор тормозной системы, левый нижний угол. Заблокированы, пока подключён TrainSim |
| `hintsButton` | Подписи зон, правый нижний угол |

## Попапы

`m_popups` хранит панели по ключу зоны: `PT` — CCB, `E70` — E-70, `SB1`, `HB1`, `SB2`, `HB2` — шкафы. Обе пневмопанели дополнительно лежат в типизированных полях `m_ccbPanel` и `m_e70Panel`.

Клик по `link_*` открывает панель зоны по центру окна поверх затемнения `frameView` (`rgba(0,0,0,140)`). Для `link_PT` панель выбирает `getPneumoPanel()` по текущей тормозной системе. Повторный клик по той же зоне, клик по другой зоне или клик по затемнению вне панели закрывает текущую.

```cpp
if (!m_frameRect.contains(mouseEvent->pos()))
{
    closeFrame();
    return true;
}
```

Панели только прячутся, а не удаляются. Положения органов сохраняются между открытиями.

## Органы

Каждый орган — `Wag9SpriteSwitch`, `QLabel` с набором кадров `<sprite>_01.png` … `<sprite>_NN.png`. `objectName` органа совпадает с именем поля в proto, по нему `Wag9Fs` читает положение.

```cpp
place("ul_coc", "SwitchBlack2", {683, 136}, 2, 1);   // name, sprite, position, frames, initial frame
```

Режимы нажатия (`SwitchActuation`):

- `Cycle` — клик переводит на следующий кадр, после последнего возвращается к первому. `position()` — номер кадра с нуля.
- `Lamp` — кнопка с подсветкой (`sb1_configuration_button`). Пока кнопка нажата, показывается кадр нажатия. Отпускание над кнопкой переключает лампу. `position()` — 0 или 1.

`framesOf(folder, sprite, frameCount)` собирает список кадров из `:/Wag9/fs/<folder>/`.

## Звуки

Своих звуков у WAG-9 нет, они взяты из прошлых ФС и лежат в `res/fs/sounds/`. Играет их `QSound::play` (Qt5::Multimedia, плагин `audio/qtaudio_windows.dll` рядом с exe).

| Орган | Звук | Откуда |
| --- | --- | --- |
| Автоматы шкафов | `Breaker.wav` | Class80 `hitachi/sounds/switch.wav` |
| Переключатели 152, 154, 160, 237, SIMULATION, PAN-SEL-SW, PASS/GOODS, G/P | `Rotary.wav` | Class158 `22/Rotary_switch.wav` |
| Краны CCB и E-70, ключи PANS COC, PANTOG | `KeyTurn.wav` | Class158 `20/key_turn.wav` |
| Кнопка CONFIGURATION, контакторы, Reset пожарного блока | `ButtonPress.wav`, при отпускании `ButtonRelease.wav` | Class158 `10/` |
| 78 OCR | `Microswitch.wav` | Class158 `21/microswitch.wav` |
| ISOLATING HANDLE | `HandlePull.wav` вверх, `HandlePush.wav` вниз | Class158 `3/` |

`setSounds(list)` задаёт звук клика, который ставит орган на кадр N: `list[N]`, а если список короче, то последний. Одного звука хватает на все кадры. `setReleaseSound` — звук отпускания кнопки. Звук играет только от клика: положения, пришедшие от симулятора через `setPosition`, звука не дают, иначе пакеты раз в 100 мс трещали бы. Брались только 16-битные WAV: 32-битные `QSound` может не проиграть.

## Шкафы

`Wag9CubiclePanel(zone)` берёт фон `cubicle/<zone>_Background.png` и кладёт органы своего шкафа. Ряды одинаковых автоматов задаются функцией `addRow`: спрайт, общая `y`, список `x` и список имён.

Переключатель 154 (`sb1_bogie_cut_out`) выбирается из меню: режим `SwitchActuation::Choose`, пункты задаёт `setChoices` в `buildSb1`.

В SB1 под автоматами стоят два реле и два контактора (спрайт `BTN_White1`). Их состояние определяет симулятор:

- **Реле** (`SwitchActuation::Indicator`) — табличка: белая — норма, красная — реле сработало. Клик ничего не делает. Состояние приходит в полях `sb1_relay_*_tripped` входящего сообщения.
- **Контакторы** (`SwitchActuation::PushIn`) — кнопка: утоплена — контактор замкнут, выскочила — разомкнут. Когда симулятор присылает `sb1_*_contactor*_closed = false`, кнопка выскакивает. Обучаемый может утопить её обратно, и тогда в исходящем пакете растёт счётчик нажатий (`sb1_power_supply_cab_contactor`, `sb1_auxiliary_contactor_vcb`). Увидев, что число выросло, симулятор пытается замкнуть контактор; если неисправность осталась, кнопка выскочит снова. Счётчик, а не `bool`, нужен, чтобы симулятор не пропустил нажатие из-за старого пакета «разомкнут», пришедшего сразу после клика.

**78 OCR** (реле максимального тока, `SwitchActuation::Reset`, кадры `OCR_01…05`) стоит справа в SB1. Кадр 1 (`OCR_01`) — норма, кадр 2 (`OCR_02`) — реле сработало, поднят красный флажок «Locked». При старте реле показано сработавшим. Клик по белой ручке справа (левая половина спрайта с флажком не кликается) сбрасывает реле: ручка делает оборот, флажок уходит вниз (кадры 3–5, по 100 мс), и в исходящем пакете растёт счётчик сбросов `sb1_ocr`. Состояние приходит от симулятора в поле `sb1_ocr_tripped`: если неисправность не устранена, после анимации флажок поднимется снова. Пока идёт анимация, пакеты не прерывают её.

**SB2, внизу** — четыре контактора 130.1, 211, 126.6 и 126.7/2 (`sb2_contactor_*`, спрайт `BTN_White1`, `PushIn`). Работают как контакторы SB1: симулятор присылает `sb2_contactor_*_closed`, при `false` кнопка выскакивает, утопленная кнопка увеличивает счётчик в исходящем пакете. Настоящих названий у контакторов пока нет, имена по номерам на табличках.

**SB2, ITX 6340 Fire Detection Unit.** Кнопка Reset (`sb2_fire_detection_reset`, спрайт `BTN_Black01`, `SwitchActuation::Momentary`) — кнопка без фиксации: пока нажата, показан кадр 2, отпустили — кадр 1; каждое нажатие увеличивает счётчик в исходящем пакете (TSD SS15: после пожара блок сбрасывают этой кнопкой). Четыре лампы — кадры ламп E-70, при старте погашены, цвет постоянный: In Operation — зелёная (`fire_in_operation`), Fault / Malfunction — жёлтая (`fire_fault`), Alarm Smoke Detector 1 и 2 — красные (`fire_alarm_smoke_1/2`). Calibration — подстроечный винт, не лампа.

## Пневмопанели

**CCB** (`Wag9PneumoPanel`) — фон `pneumo/ccb/Background.png`, 17 органов, манометр. Координаты в `place` — левый верхний угол стартового кадра. Все кадры одного спрайта одного размера, поэтому смена стартового кадра орган не сдвигает.

Направление ON нарисовано стрелкой на табличке каждого крана (`↓ON`, `↑ON`, `←ON`): во включённом положении рукоятка смотрит по стрелке. По ответу заказчика при старте все краны ON, кроме DEAD ENGINE (на ведущем локомотиве он закрыт), PAN-SEL-SW стоит в AUTO, а PASS/GOODS и G/P — в GOODS: WAG-9 грузовой локомотив.

| Орган | Спрайт | Кадров | Стартовый кадр | Положение при старте |
| --- | --- | --- | --- | --- |
| EC-COC, TC2-COC, TC1-COC | `SwitchBlack2` | 2 | 1 | ON, вертикально |
| 21(SIFA)-COC | `SwitchRed1` | 2 | 1 | ON, вертикально |
| FP-COC | `SwitchYellow1` | 2 | 1 | ON, горизонтально |
| SAND1-COC, SAND2-COC | `SwitchBlack3` | 2 | 1 | ON, вертикально |
| UL-COC, CB-COC | `SwitchBlack2` | 2 | 0 | ON, горизонтально |
| PANS COC | `SwitchKey` | 2 | 1 | ON, вертикально |
| PAN1.COC, PAN2.COC | `SwitchBlack2` | 2 | 0 | ON, горизонтально |
| PAN-SEL-SW | `SwitchBlack1` | 3 | 2 | AUTO (кадры: P1, P2, AUTO) |
| PASS/GOODS | `SwitchBlack4` | 2 | 0 | GOODS (кадры: GOODS, PASS) |
| PER-COC | `SwitchRed1` | 2 | 1 | ON, вертикально |
| DEAD ENGINE | `SwitchYellow2` | 2 | 0 | закрыт |
| G/P | `SwitchYellow3` | 2 | 0 | G (кадры: G, P) |

Имена файлов не совпадают с цветом органа: `SwitchKey` — синий рычаг PANS, `SwitchYellow1` — серый FP.

**E-70** (`Wag9PneumoE70Panel`) — рамка `BaseFrame.png` и прокручиваемая картинка `Frame.png`, уменьшенная до ширины области прокрутки. Координаты в `place` и спрайты нарисованы для картинки шириной 1000 px (`kDesignWidth`), а `m_scale` равен ширине области, делённой на 1000. Поэтому `Frame.png` можно заменить картинкой большего разрешения (сейчас 2000×4000): органы не сдвинутся и не уменьшатся. Для рычагов, которые вращаются не вокруг центра кадра, передаётся точка оси `hinge`.

Два чёрных рычага в середине панели — краны 74 (`emergency_cock`, слева) и 70 (`brake_pipe_cock`, справа). У них, как и у 47 (`dead_engine`), рукоятка горизонтально — открыт, вертикально — закрыт. У 136 (`brake_feed_pipe`, чёрный рычаг под табличкой BRAKE FEED PIPE) наоборот: горизонтально — закрыт, повёрнут вниз (против часовой) — открыт. Серый шаровой кран рядом с ним нарисован на фоне и не кликается. При старте краны стоят как у исправного ведущего локомотива по табличке «ISOLATING COCK POSITION»: 74, 70 и 136 открыты, 47 закрыт.

**ISOLATING HANDLE** (`isolating_handle`, спрайт `IsolatingHandle`, кадры 1–5, `SwitchActuation::Lever`) — ручка слева над табличкой ISOLATING HANDLE. Кадр 1 — ручка висит вниз (норма, при старте), кадр 5 — поднята вверх. Клик проигрывает промежуточные кадры по 100 мс к другому крайнему положению; клик во время движения ничего не делает. В исходящем пакете `isolating_handle`: `true` — поднята, `false` — внизу. Пока ручка движется, в пакет уже уходит положение, к которому она идёт.

Лампы PROCESSOR FAULT, SYSTEM FAULT и PSU NORMAL — `QLabel` с именами `processor_fault`, `system_fault`, `psu_normal`. Цвет у каждой лампы свой и не меняется: PROCESSOR FAULT и SYSTEM FAULT красные, PSU NORMAL зелёная. Симулятор присылает только «горит / не горит», лампу переключает `setLed(name, on)`. При старте все три погашены. На локомотиве PSU NORMAL загорается после ключа BL, а аварийные лампы — при неисправности блока; решает это симулятор.

**Манометр.** На обеих панелях стрелка — `Wag9Needle`. Шкала 0…10 кгс/см² на 270° по часовой (`kPantoGaugeMax`, `kPantoGaugeSweep` в `Wag9Needle.h`). Картинка стрелки в исходном виде указывает на ноль, ось — центр картинки. Значение задаёт `setPressure(value)` панели.

## Тормозная система

На установке стоит одна тормозная система, CCB или E-70: её определяет кран машиниста, который поставляет заказчик. Обе в одном симуляторе не бывают. Систему при старте ФС задаёт конфиг:

```xml
<FS>
    <BrakeSystem>CCB</BrakeSystem>   <!-- CCB or E70 -->
</FS>
```

`Wag9Configuration::brakeSystem()` читает это значение. Без узла или при неизвестном значении берётся CCB, а в лог пишется предупреждение. `Wag9Fs::init` вызывает `setBrakeSystem`, а тот ставит `m_brakeSystem`, отмечает нужную кнопку под `QSignalBlocker` и меняет фон. От системы зависят:

- какая пневмопанель открывается по `link_PT`;
- какой блок, `pneumo_ccb` или `pneumo_e70`, уходит в исходящем пакете (по нему симулятор и узнаёт систему);
- фон окна.

Пока TrainSim не подключён, систему можно сменить кнопками `pneumoCcb` и `pneumoE70`. Выбор действует до перезапуска ФС, в конфиг он не сохраняется. Когда TrainSim подключается, `setBrakeSystemLocked` блокирует кнопки: на работающем локомотиве оборудование не меняется. Блокировку ставят и снимают сигналы сервера `connected` и `disconnected`, а `disconnected` приходит через 10 секунд тишины.

Сервер не отличает TrainSim от тестера, поэтому при `<Debug>True</Debug>` кнопки не блокируются: иначе любой открытый тестер запирал бы их.

## Пантографы

Кадры: `res/fs/panto/left/01.png` … `10.png` и то же для `right`. Кадр 01 — опущен, кадр 10 — поднят. Папка кадров зависит только от того, с какого края картинки стоит пантограф: `left` — у левого края вида (рычаг уходит вправо), `right` — у правого.

Виды зеркальные: на правом виде слева CAB-2, справа CAB-1; на левом виде наоборот. Пантограф 1 стоит у CAB-1, пантограф 2 — у CAB-2 (TSD SS14: при движении из кабины 2 без пантографа 1 переключатель ставят в II; в AUTO поднимается пантограф, дальний от активной кабины).

| | Правый вид | Левый вид |
| --- | --- | --- |
| пантограф 1 (CAB-1) | справа, место `pan_right_2`, кадры `right` | слева, место `pan_left_1`, кадры `left` |
| пантограф 2 (CAB-2) | слева, место `pan_right_1`, кадры `left` | справа, место `pan_left_2`, кадры `right` |

Цифры в именах кнопок `pan_*` в `.ui` означают край вида (1 — левый, 2 — правый), а не номер пантографа.

Каждый пантограф нарисован дважды: на правом и на левом виде локомотива. На место каждой кнопки `pan_*` `addPantographView` кладёт `KeySwitchButton` с кадрами подъёма и теми же кадрами задом наперёд для опускания, а саму кнопку прячет. Кликать по пантографам нельзя: их поднимают из кабины.

Положение присылает симулятор в полях `pantograph_1_raised` и `pantograph_2_raised`. `setPantographPair` двигает оба вида одного пантографа вместе.

Пока идёт анимация (~0,6 с), пакеты для этого пантографа пропускаются. `KeySwitchButton` обновляет своё состояние только в конце анимации, поэтому `setState` посреди неё запустил бы анимацию заново, и при пакетах раз в 100 мс пантограф никогда бы не доехал. Если состояние сменилось во время анимации, его применит первый пакет после неё.

## Вентиляторы и VCB

Поверх фона главного окна лежат накладки `Wag9StatusSprite` (кадры в `res/fs/blowers/` и `res/fs/vcb/`). Кликать по ним нельзя, состояние присылает симулятор.

| Накладка | Правый вид | Левый вид |
| --- | --- | --- |
| вентилятор ТЭД (широкий, `*_TMB`, 75×117) | TMB-2, (481, 264) | TMB-1, (481, 773) |
| вентилятор машинного отделения (узкий, `*_MRB`, 75×108) | MRB-1, (1118, 277) | MRB-2, (1118, 786) |
| VCB на крыше (`VCBOff_*`, 56×26) | (1027, 169) | (844, 678), кадры отражены по горизонтали |

Номера вентиляторов взяты из TSD: TMB-1 и MRB-1 питаются через автоматы 53.1/1 и 54.1/1 в HB1, TMB-2 и MRB-2 — через 53.1/2 и 54.1/2 в HB2. HB1 стоит в половине у CAB-1 (правый вид, справа), HB2 — у CAB-2 (левый вид, справа).

Состояние вентилятора — `BlowerState`:

- `POWER_OFF` — жёлтое «POWER OFF», статично. Так вентиляторы показаны при старте.
- `WORKING` — синий бегущий свет, кадры 1→2→3 по кругу, 150 мс.
- `FAILURE` — красное «FAILURE», мерцает туда-обратно 1→6→1, 100 мс.

VCB: без ошибки накладки нет; при `vcb_failure = true` красная накладка мерцает туда-обратно 1→5→1, 100 мс. Один и тот же VCB нарисован на обоих видах, мерцают оба.

`setFrames` с тем же списком кадров ничего не делает, поэтому пакеты раз в 100 мс не перезапускают анимацию.

## Подсказки

`hintsButton` показывает и прячет `QLabel` `hint_*` с подписями PT, SB1, HB1, SB2, HB2. У подписей стоит `WA_TransparentForMouseEvents`, поэтому клик по надписи проходит в зону под ней. Если открыт попап, он остаётся поверх подписей.

**Органы шкафов от симулятора.** Все 54 автомата шкафов (поля 26–79, `true` = включён) и шесть органов SB1 (поля 80–85: переключатели 152, 154, 160, 237 с теми же enum, что в исходящем `Sb1`, SIMULATION и лампа кнопки CONFIGURATION) приходят во входящем сообщении и уходят в исходящем, как раньше. `handleIncomingPackageFromSim` передаёт каждый в `setSwitchFromSim` (положение = кадр, у кнопки с лампой 1 = горит), а тот ставит его, только если значение отличается от прошлого пришедшего (`m_switchesFromSim`). Первое значение ставится всегда: так симулятор задаёт начальное положение, а сменой значения выбивает или включает автомат. Клик обучаемого не отскакивает от старого значения в следующих пакетах. На `disconnected` память очищается.

## Связь с симулятором

`Wag9FsServer` — ZMQ-сокет `SERVER` на адресе из `Wag9.xml`. Клиентом первым подключается симулятор. Пока клиента нет, исходящие пакеты не отправляются.

**Входящие пакеты.** Сначала пакет разбирается как `TrainSimToFaultStationMessage`. Если в нём непустое поле `to_fault_station_bytes`, оттуда достаётся `FaultStationIncomingMessage`. Любой другой пакет (например, keepalive тестера) просто показывает, что клиент жив. `FaultStationInitMessage` ФС не разбирает: номер локомотива всегда `WAG9`, так договорились с TrainSim.

```protobuf
message FaultStationIncomingMessage
{
    optional double ccb_manometer_pressure = 1;   // kgf/cm2
    optional double e70_manometer_pressure = 2;
    optional bool e70_processor_fault = 3;
    optional bool e70_system_fault = 4;
    optional bool e70_psu_normal = 5;
    optional bool pantograph_1_raised = 6;
    optional bool pantograph_2_raised = 7;
    optional bool sb1_relay_control_electronics_off_tripped = 8;
    optional bool sb1_relay_time_delay_vcb_tripped = 9;
    optional bool sb1_power_supply_cab_contactor_closed = 10;
    optional bool sb1_auxiliary_contactor_vcb_closed = 11;
    optional bool sb1_ocr_tripped = 12;
    optional BlowerState traction_motor_blower_1 = 13;
    optional BlowerState traction_motor_blower_2 = 14;
    optional BlowerState machine_room_blower_1 = 15;
    optional BlowerState machine_room_blower_2 = 16;
    optional bool vcb_failure = 17;
    optional bool sb2_contactor_130_1_closed = 18;
    optional bool sb2_contactor_211_closed = 19;
    optional bool sb2_contactor_126_6_closed = 20;
    optional bool sb2_contactor_126_7_2_closed = 21;
    optional bool fire_in_operation = 22;
    optional bool fire_fault = 23;
    optional bool fire_alarm_smoke_1 = 24;
    optional bool fire_alarm_smoke_2 = 25;
    // 26–79: optional bool <breaker> — every SB1, HB1, SB2 and HB2 circuit breaker,
    // named as in the outgoing Sb1/Hb1/Sb2/Hb2, true = ON.
    // 80–85: SB1 selectors 152, 154, 160, 237 (enums as in Sb1), sb1_simulation, sb1_configuration_button.
}
```

Все поля `optional`: симулятор может слать только то, что изменилось, а `handleIncomingPackageFromSim` трогает только пришедшие поля.

**Исходящие пакеты.** Раз в 100 мс (`kReportIntervalMs`) `reportStationState` собирает `FaultStationOutgoingMessage`: блок активной пневмопанели и четыре шкафа. Поля 1 и 2 (пантографы) в нём зарезервированы: пантографы переехали во входящее сообщение. Функции `fill*` читают положение каждого органа по имени. У кранов и ключей пневмопанелей `true` = ON / открыт: для каждого крана в `fillPneumoCcb` / `fillPneumoE70` явно указан кадр ON (`isOnFrame`) с комментарием, откуда он взят. `pass_goods` и `gp` на CCB — не краны, а режим поезда: enum `TrainMode` (`TRAIN_MODE_GOODS = 0`, `TRAIN_MODE_PASSENGER = 1`). Если орган не найден, в лог пишется `Missing switch <name>` и в пакет уходит 0.

```cpp
proto::TrainSimFromFaultStationMessage wrapper;
wrapper.set_vehicle_number("WAG9");
wrapper.set_from_fault_station_bytes(msg.SerializeAsString());
```

Если от симулятора 10 секунд нет пакетов, сервер забывает `routingId` и шлёт `disconnected`.

Пакет `proto.wagwap.faultstation` в C++ называется `proto::wagwap::faultstation`. Файл и пакет общие с WAP-7: proto в обоих проектах одинаковый, локомотив различает только `vehicle_number` в обёртке. Значения enum в proto3 живут в области пакета, поэтому у них префикс типа: `SELECTOR_152_O`, `SELECTOR_154_I_PLUS_II`.

## Тестеры

Оба скрипта в `tools/` заменяют симулятор. Сначала нужно запустить `wag9_fs`. Скрипты говорят на ZMTP сами, без pyzmq: установленный pyzmq собран без сокетов `CLIENT`/`SERVER`.

```bat
python tools/fs_receive_from_server.py            :: window with every field of the outgoing packet
python tools/fs_receive_from_server.py --check    :: check one startup packet and exit

python tools/fs_send_to_server.py                 :: window: gauges, lamps, pantographs
python tools/fs_send_to_server.py --ccb 5 --e70 3.5 --psu-normal on
python tools/fs_send_to_server.py --pantograph-1 up
python tools/fs_send_to_server.py --sweep         :: swing needles, blink lamps, raise/lower pantographs
```

В окне передатчик отвечает на нажатия так, как ответил бы симулятор. Он читает исходящие пакеты станции и, когда вырос счётчик нажатий, делает следующее: контактору ставит «замкнут», у 78 OCR снимает «сработало», а Reset пожарного блока гасит Alarm Smoke 1 и 2. Галочка «отвечать на нажатия как симулятор» это выключает.

`--check` сверяет стартовый пакет с таблицей `STARTUP` в `fs_receive_from_server.py`: поля, которые у исправного поезда не равны нулю. При смене стартового кадра органа таблицу нужно поправить.

Оба тестера можно держать открытыми одновременно.
