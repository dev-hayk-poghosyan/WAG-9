#include "Wag9Fs.h"
#include "Wag9CubiclePanel.h"
#include "Wag9PneumoPanel.h"
#include "Wag9PneumoE70Panel.h"
#include "Wag9SpriteSwitch.h"
#include "Wag9StatusSprite.h"

#include <QDebug>
#include <QLabel>
#include <QMouseEvent>
#include <QPixmap>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QStringList>
#include <QButtonGroup>

#include <algorithm>

namespace
{

const QString kPneumoCcb = QStringLiteral("PT");
const QString kPneumoE70 = QStringLiteral("E70");
const QString kSb1 = QStringLiteral("SB1");
const QString kHb1 = QStringLiteral("HB1");
const QString kSb2 = QStringLiteral("SB2");
const QString kHb2 = QStringLiteral("HB2");

constexpr int kReportIntervalMs = 100;
constexpr int kPantographFrameCount = 10;

const QString kBackgroundCcb = QStringLiteral(":/Wag9/fs/WAG9_FS_Background_CCB.png");
const QString kBackgroundE70 = QStringLiteral(":/Wag9/fs/WAG9_FS_Background_E70.png");

int positionOf(QWidget* panel, const char* name)
{
    if (!panel)
    {
        qWarning() << "Missing panel for" << name;
        return 0;
    }

    auto* sw = panel->findChild<Wag9SpriteSwitch*>(QLatin1String(name));
    if (!sw)
    {
        qWarning() << "Missing switch" << name;
        return 0;
    }

    return sw->position();
}

bool flagOf(QWidget* panel, const char* name)
{
    return positionOf(panel, name) != 0;
}

bool isOnFrame(QWidget* panel, const char* name, int frame)
{
    return positionOf(panel, name) == frame;
}

Wag9SpriteSwitch* switchOf(QWidget* panel, const char* name)
{
    auto* sw = panel ? panel->findChild<Wag9SpriteSwitch*>(QLatin1String(name)) : nullptr;
    if (!sw)
    {
        qWarning() << "Missing switch" << name;
    }
    return sw;
}

int pressesOf(QWidget* panel, const char* name)
{
    auto* sw = switchOf(panel, name);
    return sw ? sw->pressCount() : 0;
}

void setFrameOf(QWidget* panel, const char* name, int frame)
{
    if (auto* sw = switchOf(panel, name))
    {
        sw->setPosition(frame);
    }
}

void setLampOf(QWidget* panel, const char* name, bool on, const QString& onPicture)
{
    auto* lamp = panel ? panel->findChild<QLabel*>(QLatin1String(name)) : nullptr;
    if (!lamp)
    {
        qWarning() << "Missing lamp" << name;
        return;
    }
    lamp->setPixmap(QPixmap(on ? onPicture : QStringLiteral(":/Wag9/fs/pneumo/e70/LED_Off.png")));
}

void fillPneumoCcb(proto::wagwap::faultstation::PneumoCCB* ccb, QWidget* panel)
{
    ccb->set_ec_coc(isOnFrame(panel, "ec_coc", 1));             // ↓ON, frame 2 vertical
    ccb->set_tc2_coc(isOnFrame(panel, "tc2_coc", 1));           // ↓ON
    ccb->set_tc1_coc(isOnFrame(panel, "tc1_coc", 1));           // ↓ON
    ccb->set_sifa_coc(isOnFrame(panel, "sifa_coc", 1));         // ↑ON
    ccb->set_fp_coc(isOnFrame(panel, "fp_coc", 1));             // ←ON, frame 2 horizontal
    ccb->set_sand1_coc(isOnFrame(panel, "sand1_coc", 1));       // ↑ON
    ccb->set_sand2_coc(isOnFrame(panel, "sand2_coc", 1));       // ↑ON
    ccb->set_ul_coc(isOnFrame(panel, "ul_coc", 0));             // ←ON, frame 1 horizontal
    ccb->set_cb_coc(isOnFrame(panel, "cb_coc", 0));             // ←ON
    ccb->set_pans_coc(isOnFrame(panel, "pans_coc", 1));         // ↓ON, IG-38 key vertical
    ccb->set_pan1_coc(isOnFrame(panel, "pan1_coc", 0));         // ←ON
    ccb->set_pan2_coc(isOnFrame(panel, "pan2_coc", 0));         // ←ON
    ccb->set_pan_sel_sw(positionOf(panel, "pan_sel_sw"));
    ccb->set_pass_goods(static_cast<proto::wagwap::faultstation::TrainMode>(positionOf(panel, "pass_goods")));   // frame 1 GOODS, frame 2 PASS
    ccb->set_per_coc(isOnFrame(panel, "per_coc", 1));           // ↑ON
    ccb->set_dead_engine(isOnFrame(panel, "dead_engine", 1));   // frame 2 points to OPEN
    ccb->set_gp(static_cast<proto::wagwap::faultstation::TrainMode>(positionOf(panel, "gp")));                   // frame 1 G, frame 2 P
}


void fillPneumoE70(proto::wagwap::faultstation::PneumoE70* e70, QWidget* panel)
{
    e70->set_pan_sel_sw(positionOf(panel, "pan_sel_sw"));
    e70->set_emergency_cock(isOnFrame(panel, "emergency_cock", 0));     // 74
    e70->set_brake_pipe_cock(isOnFrame(panel, "brake_pipe_cock", 0));   // 70
    e70->set_pan1(isOnFrame(panel, "pan1", 0));
    e70->set_pan2(isOnFrame(panel, "pan2", 0));
    e70->set_vcb(isOnFrame(panel, "vcb", 0));
    e70->set_pantog(isOnFrame(panel, "pantog", 0));
    e70->set_brake_feed_pipe(isOnFrame(panel, "brake_feed_pipe", 1));
    e70->set_dead_engine(isOnFrame(panel, "dead_engine", 0));
    e70->set_sand_1(isOnFrame(panel, "sand_1", 0));
    e70->set_sand_2(isOnFrame(panel, "sand_2", 0));
    e70->set_isolating_handle(isOnFrame(panel, "isolating_handle", 4));
}

void fillSb1(proto::wagwap::faultstation::Sb1* sb1, QWidget* panel)
{
    sb1->set_sb1_failure_mode_operation(
        static_cast<proto::wagwap::faultstation::Selector152>(positionOf(panel, "sb1_failure_mode_operation")));
    sb1->set_sb1_bogie_cut_out(
        static_cast<proto::wagwap::faultstation::Selector154>(positionOf(panel, "sb1_bogie_cut_out")));
    sb1->set_sb1_configuration_switch(
        static_cast<proto::wagwap::faultstation::Selector160>(positionOf(panel, "sb1_configuration_switch")));
    sb1->set_sb1_vigilance_device_cut_off(
        static_cast<proto::wagwap::faultstation::Selector237>(positionOf(panel, "sb1_vigilance_device_cut_off")));
    sb1->set_sb1_simulation(flagOf(panel, "sb1_simulation"));
    sb1->set_sb1_configuration_button(flagOf(panel, "sb1_configuration_button"));
    sb1->set_sb1_drivers_cab(flagOf(panel, "sb1_drivers_cab"));
    sb1->set_sb1_panto_vcb_control(flagOf(panel, "sb1_panto_vcb_control"));
    sb1->set_sb1_24v_48v_power_supply(flagOf(panel, "sb1_24v_48v_power_supply"));
    sb1->set_sb1_lighting_front(flagOf(panel, "sb1_lighting_front"));
    sb1->set_sb1_electronics_traction_converter_1(flagOf(panel, "sb1_electronics_traction_converter_1"));
    sb1->set_sb1_power_supply_gate_units(flagOf(panel, "sb1_power_supply_gate_units"));
    sb1->set_sb1_monitoring(flagOf(panel, "sb1_monitoring"));
    sb1->set_sb1_electronics_aux_converter_1(flagOf(panel, "sb1_electronics_aux_converter_1"));
    sb1->set_sb1_central_electronics_1(flagOf(panel, "sb1_central_electronics_1"));
    sb1->set_sb1_central_electronics_2(flagOf(panel, "sb1_central_electronics_2"));
    sb1->set_sb1_speed_sensor(flagOf(panel, "sb1_speed_sensor"));
    sb1->set_sb1_power_supply_cab_contactor(pressesOf(panel, "sb1_power_supply_cab_contactor"));
    sb1->set_sb1_auxiliary_contactor_vcb(pressesOf(panel, "sb1_auxiliary_contactor_vcb"));
    sb1->set_sb1_ocr(pressesOf(panel, "sb1_ocr"));
}

void fillHb1(proto::wagwap::faultstation::Hb1* hb1, QWidget* panel)
{
    hb1->set_hb1_transformer_oil_pump(flagOf(panel, "hb1_transformer_oil_pump"));
    hb1->set_hb1_converter_oil_pump(flagOf(panel, "hb1_converter_oil_pump"));
    hb1->set_hb1_main_compressor(flagOf(panel, "hb1_main_compressor"));
    hb1->set_hb1_traction_motor_blower(flagOf(panel, "hb1_traction_motor_blower"));
    hb1->set_hb1_scavenge_blower_tm(flagOf(panel, "hb1_scavenge_blower_tm"));
    hb1->set_hb1_vent_oil_cooler(flagOf(panel, "hb1_vent_oil_cooler"));
    hb1->set_hb1_mrb1(flagOf(panel, "hb1_mrb1"));
    hb1->set_hb1_scavenge_blower_mr(flagOf(panel, "hb1_scavenge_blower_mr"));
    hb1->set_hb1_cab_ventilation(flagOf(panel, "hb1_cab_ventilation"));
    hb1->set_hb1_cab_heater(flagOf(panel, "hb1_cab_heater"));
    hb1->set_hb1_crew_fan(flagOf(panel, "hb1_crew_fan"));
}

void fillSb2(proto::wagwap::faultstation::Sb2* sb2, QWidget* panel)
{
    sb2->set_sb2_auxiliary_compressor(flagOf(panel, "sb2_auxiliary_compressor"));
    sb2->set_sb2_drivers_cab(flagOf(panel, "sb2_drivers_cab"));
    sb2->set_sb2_lighting_machine_room(flagOf(panel, "sb2_lighting_machine_room"));
    sb2->set_sb2_power_supply_gate_units(flagOf(panel, "sb2_power_supply_gate_units"));
    sb2->set_sb2_commissioning_1(flagOf(panel, "sb2_commissioning_1"));
    sb2->set_sb2_vigilance_control(flagOf(panel, "sb2_vigilance_control"));
    sb2->set_sb2_pneumatic_panel(flagOf(panel, "sb2_pneumatic_panel"));
    sb2->set_sb2_commissioning_2(flagOf(panel, "sb2_commissioning_2"));
    sb2->set_sb2_24v_48v_power_supply(flagOf(panel, "sb2_24v_48v_power_supply"));
    sb2->set_sb2_marker_lights(flagOf(panel, "sb2_marker_lights"));
    sb2->set_sb2_lighting_front(flagOf(panel, "sb2_lighting_front"));
    sb2->set_sb2_electronics_traction_converter_2(flagOf(panel, "sb2_electronics_traction_converter_2"));
    sb2->set_sb2_monitoring(flagOf(panel, "sb2_monitoring"));
    sb2->set_sb2_electronics_aux_converter_2(flagOf(panel, "sb2_electronics_aux_converter_2"));
    sb2->set_sb2_electronics_aux_converter_3(flagOf(panel, "sb2_electronics_aux_converter_3"));
    sb2->set_sb2_central_electronics_2(flagOf(panel, "sb2_central_electronics_2"));
    sb2->set_sb2_central_electronics_3(flagOf(panel, "sb2_central_electronics_3"));
    sb2->set_sb2_memotel_speedometer(flagOf(panel, "sb2_memotel_speedometer"));
    sb2->set_sb2_aux_contactor(flagOf(panel, "sb2_aux_contactor"));
    sb2->set_sb2_power_supply_air_dryer(flagOf(panel, "sb2_power_supply_air_dryer"));
    sb2->set_sb2_mcb_for_air_dryer(flagOf(panel, "sb2_mcb_for_air_dryer"));
    sb2->set_sb2_output_battery_charger(flagOf(panel, "sb2_output_battery_charger"));
    sb2->set_sb2_control_circuit_locomotive(flagOf(panel, "sb2_control_circuit_locomotive"));
    sb2->set_sb2_contactor_130_1(pressesOf(panel, "sb2_contactor_130_1"));
    sb2->set_sb2_contactor_211(pressesOf(panel, "sb2_contactor_211"));
    sb2->set_sb2_contactor_126_6(pressesOf(panel, "sb2_contactor_126_6"));
    sb2->set_sb2_contactor_126_7_2(pressesOf(panel, "sb2_contactor_126_7_2"));
    sb2->set_sb2_fire_detection_reset(pressesOf(panel, "sb2_fire_detection_reset"));
}

void fillHb2(proto::wagwap::faultstation::Hb2* hb2, QWidget* panel)
{
    hb2->set_hb2_transformer_oil_pump(flagOf(panel, "hb2_transformer_oil_pump"));
    hb2->set_hb2_converter_oil_pump(flagOf(panel, "hb2_converter_oil_pump"));
    hb2->set_hb2_main_compressor(flagOf(panel, "hb2_main_compressor"));
    hb2->set_hb2_traction_motor_blower(flagOf(panel, "hb2_traction_motor_blower"));
    hb2->set_hb2_scavenge_blower_tm(flagOf(panel, "hb2_scavenge_blower_tm"));
    hb2->set_hb2_vent_oil_cooler(flagOf(panel, "hb2_vent_oil_cooler"));
    hb2->set_hb2_m_c_room_blower(flagOf(panel, "hb2_m_c_room_blower"));
    hb2->set_hb2_scavenge_blower_mr(flagOf(panel, "hb2_scavenge_blower_mr"));
    hb2->set_hb2_circuit_breaker_for_cab_ac(flagOf(panel, "hb2_circuit_breaker_for_cab_ac"));
}

QStringList pantographFrames(const QString& direction)
{
    QStringList frames;
    for (int i = 1; i <= kPantographFrameCount; ++i)
    {
        frames << QStringLiteral(":/Wag9/fs/panto/%1/%2.png").arg(direction).arg(i, 2, 10, QLatin1Char('0'));
    }
    return frames;
}

/*
Debug aid: paints every clickable zone light blue (zone buttons on the main window and
clickable controls on all panels). Called only with <Debug>True</Debug> in Wag9.xml.
*/
void highlightClickableZones(QWidget* window)
{
    const QString zoneStyle = QStringLiteral(
        "background: rgba(0, 170, 255, 90); border: 1px solid rgb(0, 170, 255);");

    const auto zones = window->findChildren<QPushButton*>(QRegularExpression(QStringLiteral("^link_")));
    for (QPushButton* zone : zones)
    {
        zone->setStyleSheet(zoneStyle);
    }

    for (Wag9SpriteSwitch* control : window->findChildren<Wag9SpriteSwitch*>())
    {
        if (control->isClickable())
        {
            control->setStyleSheet(zoneStyle);
        }
    }
}

QStringList statusFrames(const QString& folder, const QString& name, int count)
{
    QStringList frames;
    for (int i = 1; i <= count; ++i)
    {
        frames << QStringLiteral(":/Wag9/fs/%1/%2_%3.png").arg(folder, name).arg(i, 2, 10, QLatin1Char('0'));
    }
    return frames;
}

void showBlower(Wag9StatusSprite* blower, const QString& kind, proto::wagwap::faultstation::BlowerState state)
{
    switch (state)
    {
        case proto::wagwap::faultstation::BLOWER_STATE_WORKING:
            blower->setFrames(statusFrames(QStringLiteral("blowers"), QStringLiteral("Working_") + kind, 3), 150);
            break;
        case proto::wagwap::faultstation::BLOWER_STATE_FAILURE:
            blower->setFrames(statusFrames(QStringLiteral("blowers"), QStringLiteral("Failure_") + kind, 6), 100, true);
            break;
        default:
            blower->setFrames({QStringLiteral(":/Wag9/fs/blowers/StandBy_%1.png").arg(kind)});
            break;
    }
}

}

Wag9Fs::Wag9Fs(QWidget *parent)
    : QFrame(parent)
{}

void Wag9Fs::init(std::shared_ptr<Wag9Configuration const> config)
{
    m_staticConfig = std::move(config);

    ui.setupUi(this);
    setWindowFlag(Qt::FramelessWindowHint);
    setWindowFlag(Qt::WindowStaysOnTopHint, m_staticConfig->fsSettings().topMost);
    move(m_staticConfig->fsSettings().position);
    prepareZones();
    createPantographs();
    createBlowersAndVcb();

    const QStringList zones = { kSb1, kHb1, kSb2, kHb2 };

    m_ccbPanel = new Wag9PneumoPanel(this);
    m_ccbPanel->hide();
    m_popups.insert(kPneumoCcb, m_ccbPanel);

    m_e70Panel = new Wag9PneumoE70Panel(this);
    m_e70Panel->hide();
    m_popups.insert(kPneumoE70, m_e70Panel);

    for (const QString& zone : zones)
    {
        m_popups.insert(zone, new Wag9CubiclePanel(zone, this));
        m_popups[zone]->hide();
    }

    ui.background->lower();
    ui.pneumoCcb->raise();
    ui.pneumoE70->raise();
    ui.hintsButton->raise();

    setBrakeSystem(m_staticConfig->brakeSystem());

    if (m_staticConfig->fsSettings().debug)
    {
        highlightClickableZones(this);
    }

    createServer();
}

void Wag9Fs::prepareZones()
{
    auto* links = new QButtonGroup(this);
    links->setExclusive(false);
    m_linkButtons = findChildren<QPushButton*>(QRegularExpression(QStringLiteral("^link_")));
    for (QPushButton* button : m_linkButtons)
    {
        button->setFocusPolicy(Qt::NoFocus);
        button->setCursor(Qt::PointingHandCursor);
        links->addButton(button);
    }
    connect(links, qOverload<QAbstractButton*>(&QButtonGroup::buttonClicked), this, &Wag9Fs::onLinkClicked);

    ui.frameView->installEventFilter(this);

    m_hintLabels = findChildren<QLabel*>(QRegularExpression(QStringLiteral("^hint_")));
    for (QLabel* label : m_hintLabels)
    {
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    connect(ui.hintsButton, &QPushButton::toggled, this, &Wag9Fs::setHintsVisible);

    auto *pneumoModes = new QButtonGroup(this);

    pneumoModes->setExclusive(true);
    pneumoModes->addButton(ui.pneumoCcb);
    pneumoModes->addButton(ui.pneumoE70);

    connect(ui.pneumoCcb, &QPushButton::toggled, this, &Wag9Fs::onPneumoModeToggled);
    connect(ui.pneumoE70, &QPushButton::toggled, this, &Wag9Fs::onPneumoModeToggled);
}

void Wag9Fs::onLinkClicked(QAbstractButton* button)
{
    if (!button->isChecked())
    {
        closeFrame();
        return;
    }

    for (QPushButton* other : m_linkButtons)
    {
        if (other != button)
        {
            other->setChecked(false);
        }
    }

    QString zone = button->property("zone").toString();
    QWidget* panel = zone == kPneumoCcb ? getPneumoPanel() : m_popups.value(zone);
    if (panel)
    {
        showPopup(panel);
    }
}

void Wag9Fs::setHintsVisible(bool enabled)
{
    for (QLabel* label : m_hintLabels)
    {
        label->setVisible(enabled);
        if (enabled)
        {
            label->raise();
        }
    }

    if (ui.frameView->isVisible())
    {
        ui.frameView->raise();
    }

    for (QWidget* popup : m_popups)
    {
        if (popup->isVisible())
        {
            popup->raise();
        }
    }
}

void Wag9Fs::onPneumoModeToggled(bool checked)
{
    if (checked)
    {
        setBrakeSystem(ui.pneumoE70->isChecked() ? BrakeSystem::E70 : BrakeSystem::Ccb);
    }
}

void Wag9Fs::setBrakeSystem(BrakeSystem system)
{
    const bool e70 = system == BrakeSystem::E70;

    const QSignalBlocker blockCcb(ui.pneumoCcb);
    const QSignalBlocker blockE70(ui.pneumoE70);

    m_brakeSystem = system;

    if (e70)
    {
        ui.pneumoE70->setChecked(true);
    }
    else
    {
        ui.pneumoCcb->setChecked(true);
    }

    ui.background->setPixmap(e70 ? kBackgroundE70 : kBackgroundCcb);
}

// The brake system comes from Wag9.xml and may be changed until TrainSim connects.
// A running loco can't change its equipment, so the buttons are locked while it is connected.
// In debug mode they stay enabled: the testers connect like TrainSim and would lock them.
void Wag9Fs::setBrakeSystemLocked(bool locked)
{
    if (locked && m_staticConfig->fsSettings().debug)
    {
        return;
    }

    ui.pneumoCcb->setEnabled(!locked);
    ui.pneumoE70->setEnabled(!locked);

    const Qt::CursorShape cursor = locked ? Qt::ArrowCursor : Qt::PointingHandCursor;
    ui.pneumoCcb->setCursor(cursor);
    ui.pneumoE70->setCursor(cursor);
}

QWidget *Wag9Fs::getPneumoPanel() const
{
    if (m_brakeSystem == BrakeSystem::E70)
    {
        return m_e70Panel;
    }
    return m_ccbPanel;
}

void Wag9Fs::createPantographs()
{
    const QStringList leftEnd = pantographFrames(QStringLiteral("left"));
    const QStringList rightEnd = pantographFrames(QStringLiteral("right"));

    m_pantograph1[0] = addPantographView(rightEnd, ui.pan_right_2);
    m_pantograph1[1] = addPantographView(leftEnd, ui.pan_left_1);

    m_pantograph2[0] = addPantographView(leftEnd, ui.pan_right_1);
    m_pantograph2[1] = addPantographView(rightEnd, ui.pan_left_2);
}

KeySwitchButton* Wag9Fs::addPantographView(const QStringList& frames, QPushButton* clickArea)
{
    QStringList framesDown = frames;
    std::reverse(framesDown.begin(), framesDown.end());

    auto view = new KeySwitchButton(this);
    view->setAnimationOnList(frames);
    view->setAnimationOffList(framesDown);
    view->setGeometry(clickArea->geometry());
    view->setControlButtonGeometry(view->rect());
    view->setSilent(true);
    view->init();
    view->setClickable(false);
    view->show();
    clickArea->hide();

    return view;
}

void Wag9Fs::setPantographPair(KeySwitchButton* a, KeySwitchButton* b, bool raised)
{
    const auto state = raised ? ControlButtonState::On : ControlButtonState::Off;
    for (KeySwitchButton* view : {a, b})
    {
        if (view->animationState() == KeySwitchButton::AnimationState::None)
        {
            view->setState(state);
        }
    }
}

void Wag9Fs::createBlowersAndVcb()
{
    m_tractionMotorBlower[1] = new Wag9StatusSprite(this);
    m_tractionMotorBlower[1]->move(475, 264);
    m_machineRoomBlower[0] = new Wag9StatusSprite(this);
    m_machineRoomBlower[0]->move(1113, 270);
    m_vcb[0] = new Wag9StatusSprite(this);
    m_vcb[0]->move(1023, 169);

    m_tractionMotorBlower[0] = new Wag9StatusSprite(this);
    m_tractionMotorBlower[0]->move(475, 773);
    m_machineRoomBlower[1] = new Wag9StatusSprite(this);
    m_machineRoomBlower[1]->move(1113, 780);
    m_vcb[1] = new Wag9StatusSprite(this, true);
    m_vcb[1]->move(844, 678);

    for (int i = 0; i < 2; ++i)
    {
        showBlower(m_tractionMotorBlower[i], QStringLiteral("TMB"), proto::wagwap::faultstation::BLOWER_STATE_POWER_OFF);
        showBlower(m_machineRoomBlower[i], QStringLiteral("MRB"), proto::wagwap::faultstation::BLOWER_STATE_POWER_OFF);
    }
    setVcbFailure(false);
}

void Wag9Fs::setVcbFailure(bool failure)
{
    const QStringList frames = failure ? statusFrames(QStringLiteral("vcb"), QStringLiteral("VCBOff"), 5) : QStringList();
    for (Wag9StatusSprite* vcb : m_vcb)
    {
        vcb->setFrames(frames, 100, true);
    }
}

void Wag9Fs::showPopup(QWidget* panel)
{
    hidePopups();

    m_frameRect = QRect(
        (width() - panel->width()) / 2,
        (height() - panel->height()) / 2,
        panel->width(),
        panel->height());

    ui.frameView->show();
    ui.frameView->raise();
    panel->setGeometry(m_frameRect);
    panel->show();
    panel->raise();
}

void Wag9Fs::hidePopups()
{
    for (QWidget* popup : m_popups)
    {
        popup->hide();
    }
}

void Wag9Fs::closeFrame()
{
    for (QPushButton* button : m_linkButtons)
    {
        button->setChecked(false);
    }

    hidePopups();
    ui.frameView->hide();
}

bool Wag9Fs::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == ui.frameView && event->type() == QEvent::MouseButtonPress)
    {
        const auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (!m_frameRect.contains(mouseEvent->pos()))
        {
            closeFrame();
            return true;
        }
    }

    return QFrame::eventFilter(watched, event);
}

void Wag9Fs::createServer()
{
    try
    {
        m_server = std::make_unique<Wag9FsServer>(m_staticConfig->fsSettings().bindAddress);
    }
    catch (const std::exception& ex)
    {
        qCritical() << "Failed to create server" << ex.what();
        return;
    }

    connect(m_server.get(), &Wag9FsServer::messageReceived, this, &Wag9Fs::handleIncomingPackageFromSim);

    connect(m_server.get(), &Wag9FsServer::connected, this, [this] { setBrakeSystemLocked(true); });
    connect(m_server.get(), &Wag9FsServer::disconnected, this, [this]
    {
        setBrakeSystemLocked(false);
        m_switchesFromSim.clear();
    });

    m_reportTimer.setInterval(kReportIntervalMs);
    connect(&m_reportTimer, &QTimer::timeout, this, &Wag9Fs::reportStationState);
    m_reportTimer.start();
}

void Wag9Fs::reportStationState()
{
    if (!m_server || !m_server->hasClient())
    {
        return;
    }

    proto::wagwap::faultstation::FaultStationOutgoingMessage msg;
    if (m_brakeSystem == BrakeSystem::E70)
    {
        fillPneumoE70(msg.mutable_pneumo_e70(), m_e70Panel);
    }
    else
    {
        fillPneumoCcb(msg.mutable_pneumo_ccb(), m_ccbPanel);
    }

    fillSb1(msg.mutable_sb1(), m_popups.value(kSb1));
    fillHb1(msg.mutable_hb1(), m_popups.value(kHb1));
    fillSb2(msg.mutable_sb2(), m_popups.value(kSb2));
    fillHb2(msg.mutable_hb2(), m_popups.value(kHb2));

    m_server->sendMessage(msg);
}

void Wag9Fs::handleIncomingPackageFromSim(const proto::wagwap::faultstation::FaultStationIncomingMessage& msg)
{
    if (msg.has_ccb_manometer_pressure())
    {
        m_ccbPanel->setPressure(msg.ccb_manometer_pressure());
    }

    if (msg.has_e70_manometer_pressure())
    {
        m_e70Panel->setPressure(msg.e70_manometer_pressure());
    }

    if (msg.has_e70_processor_fault())
    {
        m_e70Panel->setLed(QStringLiteral("processor_fault"), msg.e70_processor_fault());
    }

    if (msg.has_e70_system_fault())
    {
        m_e70Panel->setLed(QStringLiteral("system_fault"), msg.e70_system_fault());
    }

    if (msg.has_e70_psu_normal())
    {
        m_e70Panel->setLed(QStringLiteral("psu_normal"), msg.e70_psu_normal());
    }

    if (msg.has_pantograph_1_raised())
    {
        setPantographPair(m_pantograph1[0], m_pantograph1[1], msg.pantograph_1_raised());
    }

    if (msg.has_pantograph_2_raised())
    {
        setPantographPair(m_pantograph2[0], m_pantograph2[1], msg.pantograph_2_raised());
    }

    QWidget* sb1 = m_popups.value(kSb1);

    if (msg.has_sb1_relay_control_electronics_off_tripped())
    {
        setFrameOf(sb1, "sb1_relay_control_electronics_off",
            msg.sb1_relay_control_electronics_off_tripped() ? 1 : 0);
    }
    if (msg.has_sb1_relay_time_delay_vcb_tripped())
    {
        setFrameOf(sb1, "sb1_relay_time_delay_vcb", 
            msg.sb1_relay_time_delay_vcb_tripped() ? 1 : 0);
    }
    if (msg.has_sb1_power_supply_cab_contactor_closed())
    {
        setFrameOf(sb1, "sb1_power_supply_cab_contactor",
            msg.sb1_power_supply_cab_contactor_closed() ? 0 : 1);
    }
    if (msg.has_sb1_auxiliary_contactor_vcb_closed())
    {
        setFrameOf(sb1, "sb1_auxiliary_contactor_vcb",
            msg.sb1_auxiliary_contactor_vcb_closed() ? 0 : 1);
    }
    if (msg.has_sb1_ocr_tripped())
    {
        setFrameOf(sb1, "sb1_ocr", msg.sb1_ocr_tripped() ? 1 : 0);
    }

    if (msg.has_traction_motor_blower_1())
    {
        showBlower(m_tractionMotorBlower[0], QStringLiteral("TMB"), msg.traction_motor_blower_1());
    }
    if (msg.has_traction_motor_blower_2())
    {
        showBlower(m_tractionMotorBlower[1], QStringLiteral("TMB"), msg.traction_motor_blower_2());
    }
    if (msg.has_machine_room_blower_1())
    {
        showBlower(m_machineRoomBlower[0], QStringLiteral("MRB"), msg.machine_room_blower_1());
    }
    if (msg.has_machine_room_blower_2())
    {
        showBlower(m_machineRoomBlower[1], QStringLiteral("MRB"), msg.machine_room_blower_2());
    }
    if (msg.has_vcb_failure())
    {
        setVcbFailure(msg.vcb_failure());
    }

    QWidget* sb2 = m_popups.value(kSb2);

    if (msg.has_sb2_contactor_130_1_closed())
    {
        setFrameOf(sb2, "sb2_contactor_130_1", msg.sb2_contactor_130_1_closed() ? 0 : 1);
    }
    if (msg.has_sb2_contactor_211_closed())
    {
        setFrameOf(sb2, "sb2_contactor_211", msg.sb2_contactor_211_closed() ? 0 : 1);
    }
    if (msg.has_sb2_contactor_126_6_closed())
    {
        setFrameOf(sb2, "sb2_contactor_126_6", msg.sb2_contactor_126_6_closed() ? 0 : 1);
    }
    if (msg.has_sb2_contactor_126_7_2_closed())
    {
        setFrameOf(sb2, "sb2_contactor_126_7_2", msg.sb2_contactor_126_7_2_closed() ? 0 : 1);
    }

    const QString green = QStringLiteral(":/Wag9/fs/pneumo/e70/LED_Green_On.png");
    const QString yellow = QStringLiteral(":/Wag9/fs/pneumo/e70/LED_Yellow_On.png");
    const QString red = QStringLiteral(":/Wag9/fs/pneumo/e70/LED_Red_On.png");

    if (msg.has_fire_in_operation())
    {
        setLampOf(sb2, "fire_in_operation", msg.fire_in_operation(), green);
    }
    if (msg.has_fire_fault())
    {
        setLampOf(sb2, "fire_fault", msg.fire_fault(), yellow);
    }
    if (msg.has_fire_alarm_smoke_1())
    {
        setLampOf(sb2, "fire_alarm_smoke_1", msg.fire_alarm_smoke_1(), red);
    }
    if (msg.has_fire_alarm_smoke_2())
    {
        setLampOf(sb2, "fire_alarm_smoke_2", msg.fire_alarm_smoke_2(), red);
    }

    QWidget* hb1 = m_popups.value(kHb1);
    QWidget* hb2 = m_popups.value(kHb2);

    if (msg.has_sb1_drivers_cab())
    {
        setSwitchFromSim(sb1, "sb1_drivers_cab", msg.sb1_drivers_cab() ? 1 : 0);
    }
    if (msg.has_sb1_panto_vcb_control())
    {
        setSwitchFromSim(sb1, "sb1_panto_vcb_control", msg.sb1_panto_vcb_control() ? 1 : 0);
    }
    if (msg.has_sb1_24v_48v_power_supply())
    {
        setSwitchFromSim(sb1, "sb1_24v_48v_power_supply", msg.sb1_24v_48v_power_supply() ? 1 : 0);
    }
    if (msg.has_sb1_lighting_front())
    {
        setSwitchFromSim(sb1, "sb1_lighting_front", msg.sb1_lighting_front() ? 1 : 0);
    }
    if (msg.has_sb1_electronics_traction_converter_1())
    {
        setSwitchFromSim(sb1, "sb1_electronics_traction_converter_1", msg.sb1_electronics_traction_converter_1() ? 1 : 0);
    }
    if (msg.has_sb1_power_supply_gate_units())
    {
        setSwitchFromSim(sb1, "sb1_power_supply_gate_units", msg.sb1_power_supply_gate_units() ? 1 : 0);
    }
    if (msg.has_sb1_monitoring())
    {
        setSwitchFromSim(sb1, "sb1_monitoring", msg.sb1_monitoring() ? 1 : 0);
    }
    if (msg.has_sb1_electronics_aux_converter_1())
    {
        setSwitchFromSim(sb1, "sb1_electronics_aux_converter_1", msg.sb1_electronics_aux_converter_1() ? 1 : 0);
    }
    if (msg.has_sb1_central_electronics_1())
    {
        setSwitchFromSim(sb1, "sb1_central_electronics_1", msg.sb1_central_electronics_1() ? 1 : 0);
    }
    if (msg.has_sb1_central_electronics_2())
    {
        setSwitchFromSim(sb1, "sb1_central_electronics_2", msg.sb1_central_electronics_2() ? 1 : 0);
    }
    if (msg.has_sb1_speed_sensor())
    {
        setSwitchFromSim(sb1, "sb1_speed_sensor", msg.sb1_speed_sensor() ? 1 : 0);
    }
    if (msg.has_sb1_failure_mode_operation())
    {
        setSwitchFromSim(sb1, "sb1_failure_mode_operation", msg.sb1_failure_mode_operation());
    }
    if (msg.has_sb1_bogie_cut_out())
    {
        setSwitchFromSim(sb1, "sb1_bogie_cut_out", msg.sb1_bogie_cut_out());
    }
    if (msg.has_sb1_configuration_switch())
    {
        setSwitchFromSim(sb1, "sb1_configuration_switch", msg.sb1_configuration_switch());
    }
    if (msg.has_sb1_vigilance_device_cut_off())
    {
        setSwitchFromSim(sb1, "sb1_vigilance_device_cut_off", msg.sb1_vigilance_device_cut_off());
    }
    if (msg.has_sb1_simulation())
    {
        setSwitchFromSim(sb1, "sb1_simulation", msg.sb1_simulation() ? 1 : 0);
    }
    if (msg.has_sb1_configuration_button())
    {
        setSwitchFromSim(sb1, "sb1_configuration_button", msg.sb1_configuration_button() ? 1 : 0);
    }

    if (msg.has_hb1_transformer_oil_pump())
    {
        setSwitchFromSim(hb1, "hb1_transformer_oil_pump", msg.hb1_transformer_oil_pump() ? 1 : 0);
    }
    if (msg.has_hb1_converter_oil_pump())
    {
        setSwitchFromSim(hb1, "hb1_converter_oil_pump", msg.hb1_converter_oil_pump() ? 1 : 0);
    }
    if (msg.has_hb1_main_compressor())
    {
        setSwitchFromSim(hb1, "hb1_main_compressor", msg.hb1_main_compressor() ? 1 : 0);
    }
    if (msg.has_hb1_traction_motor_blower())
    {
        setSwitchFromSim(hb1, "hb1_traction_motor_blower", msg.hb1_traction_motor_blower() ? 1 : 0);
    }
    if (msg.has_hb1_scavenge_blower_tm())
    {
        setSwitchFromSim(hb1, "hb1_scavenge_blower_tm", msg.hb1_scavenge_blower_tm() ? 1 : 0);
    }
    if (msg.has_hb1_vent_oil_cooler())
    {
        setSwitchFromSim(hb1, "hb1_vent_oil_cooler", msg.hb1_vent_oil_cooler() ? 1 : 0);
    }
    if (msg.has_hb1_mrb1())
    {
        setSwitchFromSim(hb1, "hb1_mrb1", msg.hb1_mrb1() ? 1 : 0);
    }
    if (msg.has_hb1_scavenge_blower_mr())
    {
        setSwitchFromSim(hb1, "hb1_scavenge_blower_mr", msg.hb1_scavenge_blower_mr() ? 1 : 0);
    }
    if (msg.has_hb1_cab_ventilation())
    {
        setSwitchFromSim(hb1, "hb1_cab_ventilation", msg.hb1_cab_ventilation() ? 1 : 0);
    }
    if (msg.has_hb1_cab_heater())
    {
        setSwitchFromSim(hb1, "hb1_cab_heater", msg.hb1_cab_heater() ? 1 : 0);
    }
    if (msg.has_hb1_crew_fan())
    {
        setSwitchFromSim(hb1, "hb1_crew_fan", msg.hb1_crew_fan() ? 1 : 0);
    }

    if (msg.has_sb2_auxiliary_compressor())
    {
        setSwitchFromSim(sb2, "sb2_auxiliary_compressor", msg.sb2_auxiliary_compressor() ? 1 : 0);
    }
    if (msg.has_sb2_drivers_cab())
    {
        setSwitchFromSim(sb2, "sb2_drivers_cab", msg.sb2_drivers_cab() ? 1 : 0);
    }
    if (msg.has_sb2_lighting_machine_room())
    {
        setSwitchFromSim(sb2, "sb2_lighting_machine_room", msg.sb2_lighting_machine_room() ? 1 : 0);
    }
    if (msg.has_sb2_power_supply_gate_units())
    {
        setSwitchFromSim(sb2, "sb2_power_supply_gate_units", msg.sb2_power_supply_gate_units() ? 1 : 0);
    }
    if (msg.has_sb2_commissioning_1())
    {
        setSwitchFromSim(sb2, "sb2_commissioning_1", msg.sb2_commissioning_1() ? 1 : 0);
    }
    if (msg.has_sb2_vigilance_control())
    {
        setSwitchFromSim(sb2, "sb2_vigilance_control", msg.sb2_vigilance_control() ? 1 : 0);
    }
    if (msg.has_sb2_pneumatic_panel())
    {
        setSwitchFromSim(sb2, "sb2_pneumatic_panel", msg.sb2_pneumatic_panel() ? 1 : 0);
    }
    if (msg.has_sb2_commissioning_2())
    {
        setSwitchFromSim(sb2, "sb2_commissioning_2", msg.sb2_commissioning_2() ? 1 : 0);
    }
    if (msg.has_sb2_24v_48v_power_supply())
    {
        setSwitchFromSim(sb2, "sb2_24v_48v_power_supply", msg.sb2_24v_48v_power_supply() ? 1 : 0);
    }
    if (msg.has_sb2_marker_lights())
    {
        setSwitchFromSim(sb2, "sb2_marker_lights", msg.sb2_marker_lights() ? 1 : 0);
    }
    if (msg.has_sb2_lighting_front())
    {
        setSwitchFromSim(sb2, "sb2_lighting_front", msg.sb2_lighting_front() ? 1 : 0);
    }
    if (msg.has_sb2_electronics_traction_converter_2())
    {
        setSwitchFromSim(sb2, "sb2_electronics_traction_converter_2", msg.sb2_electronics_traction_converter_2() ? 1 : 0);
    }
    if (msg.has_sb2_monitoring())
    {
        setSwitchFromSim(sb2, "sb2_monitoring", msg.sb2_monitoring() ? 1 : 0);
    }
    if (msg.has_sb2_electronics_aux_converter_2())
    {
        setSwitchFromSim(sb2, "sb2_electronics_aux_converter_2", msg.sb2_electronics_aux_converter_2() ? 1 : 0);
    }
    if (msg.has_sb2_electronics_aux_converter_3())
    {
        setSwitchFromSim(sb2, "sb2_electronics_aux_converter_3", msg.sb2_electronics_aux_converter_3() ? 1 : 0);
    }
    if (msg.has_sb2_central_electronics_2())
    {
        setSwitchFromSim(sb2, "sb2_central_electronics_2", msg.sb2_central_electronics_2() ? 1 : 0);
    }
    if (msg.has_sb2_central_electronics_3())
    {
        setSwitchFromSim(sb2, "sb2_central_electronics_3", msg.sb2_central_electronics_3() ? 1 : 0);
    }
    if (msg.has_sb2_memotel_speedometer())
    {
        setSwitchFromSim(sb2, "sb2_memotel_speedometer", msg.sb2_memotel_speedometer() ? 1 : 0);
    }
    if (msg.has_sb2_aux_contactor())
    {
        setSwitchFromSim(sb2, "sb2_aux_contactor", msg.sb2_aux_contactor() ? 1 : 0);
    }
    if (msg.has_sb2_power_supply_air_dryer())
    {
        setSwitchFromSim(sb2, "sb2_power_supply_air_dryer", msg.sb2_power_supply_air_dryer() ? 1 : 0);
    }
    if (msg.has_sb2_mcb_for_air_dryer())
    {
        setSwitchFromSim(sb2, "sb2_mcb_for_air_dryer", msg.sb2_mcb_for_air_dryer() ? 1 : 0);
    }
    if (msg.has_sb2_output_battery_charger())
    {
        setSwitchFromSim(sb2, "sb2_output_battery_charger", msg.sb2_output_battery_charger() ? 1 : 0);
    }
    if (msg.has_sb2_control_circuit_locomotive())
    {
        setSwitchFromSim(sb2, "sb2_control_circuit_locomotive", msg.sb2_control_circuit_locomotive() ? 1 : 0);
    }

    if (msg.has_hb2_transformer_oil_pump())
    {
        setSwitchFromSim(hb2, "hb2_transformer_oil_pump", msg.hb2_transformer_oil_pump() ? 1 : 0);
    }
    if (msg.has_hb2_converter_oil_pump())
    {
        setSwitchFromSim(hb2, "hb2_converter_oil_pump", msg.hb2_converter_oil_pump() ? 1 : 0);
    }
    if (msg.has_hb2_main_compressor())
    {
        setSwitchFromSim(hb2, "hb2_main_compressor", msg.hb2_main_compressor() ? 1 : 0);
    }
    if (msg.has_hb2_traction_motor_blower())
    {
        setSwitchFromSim(hb2, "hb2_traction_motor_blower", msg.hb2_traction_motor_blower() ? 1 : 0);
    }
    if (msg.has_hb2_scavenge_blower_tm())
    {
        setSwitchFromSim(hb2, "hb2_scavenge_blower_tm", msg.hb2_scavenge_blower_tm() ? 1 : 0);
    }
    if (msg.has_hb2_vent_oil_cooler())
    {
        setSwitchFromSim(hb2, "hb2_vent_oil_cooler", msg.hb2_vent_oil_cooler() ? 1 : 0);
    }
    if (msg.has_hb2_m_c_room_blower())
    {
        setSwitchFromSim(hb2, "hb2_m_c_room_blower", msg.hb2_m_c_room_blower() ? 1 : 0);
    }
    if (msg.has_hb2_scavenge_blower_mr())
    {
        setSwitchFromSim(hb2, "hb2_scavenge_blower_mr", msg.hb2_scavenge_blower_mr() ? 1 : 0);
    }
    if (msg.has_hb2_circuit_breaker_for_cab_ac())
    {
        setSwitchFromSim(hb2, "hb2_circuit_breaker_for_cab_ac", msg.hb2_circuit_breaker_for_cab_ac() ? 1 : 0);
    }
}

// The simulator sends the cabinet controls in every packet. A control is moved only when the value differs
// from the one received before: the first value sets the starting position, a change trips or turns it,
// and the same old value in the next packets does not undo the trainee's click.
void Wag9Fs::setSwitchFromSim(QWidget* panel, const char* name, int position)
{
    const QString key = QString::fromLatin1(name);
    if (m_switchesFromSim.contains(key) && m_switchesFromSim.value(key) == position)
    {
        return;
    }

    m_switchesFromSim.insert(key, position);
    setFrameOf(panel, name, position);
}
