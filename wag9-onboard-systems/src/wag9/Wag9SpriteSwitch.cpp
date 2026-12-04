#include "Wag9SpriteSwitch.h"

#include <QMenu>
#include <QSound>

Wag9SpriteSwitch::Wag9SpriteSwitch(const QStringList& frames, int initial, const QPoint& center,
    QWidget* parent, SwitchActuation actuation, qreal scale)
    : QLabel(parent)
    , m_index(initial)
    , m_target(initial)
    , m_center(center)
    , m_actuation(actuation)
{
    m_frames.reserve(frames.size());
    for (const QString& frame : frames)
    {
        QPixmap pix(frame);
        if (scale != 1)
        {
            pix = pix.scaled(qRound(pix.width() * scale), qRound(pix.height() * scale),
                Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        m_frames << pix;
    }
    setCursor(Qt::PointingHandCursor);

    m_animation.setInterval(100);
    connect(&m_animation, &QTimer::timeout, this, &Wag9SpriteSwitch::stepAnimation);

    applyFrame();
}

void Wag9SpriteSwitch::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || m_actuation == SwitchActuation::Indicator)
    {
        return;
    }

    if (m_actuation == SwitchActuation::Reset)
    {
        const bool onKnob = event->pos().x() >= width() / 2;
        if (onKnob && m_index == 1 && !m_animation.isActive())
        {
            ++m_pressCount;
            m_index = 2;
            applyFrame();
            playSound(m_index);
            m_animation.start();
        }
        event->accept();
        return;
    }

    if (m_actuation == SwitchActuation::Lever)
    {
        if (!m_animation.isActive())
        {
            m_target = m_index == 0 ? m_frames.size() - 1 : 0;
            playSound(m_target);
            m_animation.start();
        }
        event->accept();
        return;
    }

    if (m_actuation == SwitchActuation::Momentary)
    {
        m_index = 1;
        ++m_pressCount;
        applyFrame();
        playSound(m_index);
        event->accept();
        return;
    }

    if (m_actuation == SwitchActuation::PushIn)
    {
        if (m_index == 1)
        {
            m_index = 0;
            ++m_pressCount;
            playSound(m_index);
        }
    }

    else if (m_actuation == SwitchActuation::Lamp)
    {
        m_index = m_on ? 2 : 1;
        playSound(m_index);
    }

    else if (m_actuation == SwitchActuation::Choose)
    {
        QMenu menu(this);

        for (const auto& choice : m_choices)
        {
            const int frame = choice.second;
            menu.addAction(choice.first, this, [this, frame] { m_index = frame; playSound(frame); });
        }

        menu.exec(event->globalPos());
    }

    else
    {
        m_index = (m_index + 1) % m_frames.size();
        playSound(m_index);
    }

    applyFrame();
    event->accept();
}

void Wag9SpriteSwitch::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && m_actuation == SwitchActuation::Momentary)
    {
        m_index = 0;
        applyFrame();
        if (!m_releaseSound.isEmpty())
        {
            QSound::play(m_releaseSound);
        }
        event->accept();
        return;
    }

    if (event->button() != Qt::LeftButton || m_actuation != SwitchActuation::Lamp)
    {
        return;
    }

    if (rect().contains(event->pos()))
    {
        m_on = !m_on;
    }
    m_index = m_on ? 3 : 0;
    applyFrame();
    if (!m_releaseSound.isEmpty())
    {
        QSound::play(m_releaseSound);
    }
    event->accept();
}

int Wag9SpriteSwitch::position() const
{
    if (m_actuation == SwitchActuation::Lamp)
    {
        return static_cast<int>(m_on);
    }

    return m_actuation == SwitchActuation::Lever ? m_target : m_index;
}

void Wag9SpriteSwitch::setChoices(const QVector<QPair<QString, int>>& choices)
{
    m_choices = choices;
}

void Wag9SpriteSwitch::setSounds(const QStringList& sounds)
{
    m_sounds = sounds;
}

void Wag9SpriteSwitch::setReleaseSound(const QString& sound)
{
    m_releaseSound = sound;
}

// Only clicks of the trainee make a sound: positions from the simulator come in silently.
void Wag9SpriteSwitch::playSound(int frame) const
{
    if (m_sounds.isEmpty())
    {
        return;
    }

    QSound::play(m_sounds.at(qMin(frame, m_sounds.size() - 1)));
}

void Wag9SpriteSwitch::setPosition(int frame)
{
    if (m_animation.isActive())
    {
        return;
    }

    // The lamp button takes the same position as position() gives: 1 = lit, 0 = dark.
    if (m_actuation == SwitchActuation::Lamp)
    {
        m_on = frame != 0;
        m_index = m_on ? 3 : 0;
        applyFrame();
        return;
    }

    if (frame != m_index && frame >= 0 && frame < m_frames.size())
    {
        m_index = frame;
        m_target = frame;
        applyFrame();
    }
}

int Wag9SpriteSwitch::pressCount() const
{
    return m_pressCount;
}

void Wag9SpriteSwitch::stepAnimation()
{
    if (m_actuation == SwitchActuation::Lever)
    {
        m_index += m_index < m_target ? 1 : -1;
        if (m_index == m_target)
        {
            m_animation.stop();
        }
        applyFrame();
        return;
    }

    m_index = m_index + 1 < m_frames.size() ? m_index + 1 : 0;
    if (m_index == 0)
    {
        m_animation.stop();
    }
    applyFrame();
}

void Wag9SpriteSwitch::applyFrame()
{
    const QPixmap& pix = m_frames.at(m_index);
    setPixmap(pix);
    setFixedSize(pix.size());
    move(m_center.x() - pix.width() / 2, m_center.y() - pix.height() / 2);
}

QStringList framesOf(const QString& folder, const QString& sprite, int frameCount)
{
    QStringList frames;

    for (int i = 1; i <= frameCount; ++i)
    {
        frames << QStringLiteral(":/Wag9/fs/%1/%2_%3.png")
            .arg(folder, sprite)
            .arg(i, 2, 10, QLatin1Char('0'));
    }
    return frames;
}

Wag9SpriteSwitch* addSwitch(QWidget* parent, const QStringList& frames, int initial, int x, int y,
    const QString& name, SwitchActuation actuation, qreal scale)
{
    const QPixmap first(frames.at(initial));
    const int width = qRound(first.width() * scale);
    const int height = qRound(first.height() * scale);
    const QPoint center(x + width / 2, y + height / 2);

    auto* sw = new Wag9SpriteSwitch(frames, initial, center, parent, actuation, scale);
    sw->setObjectName(name);
    return sw;
}