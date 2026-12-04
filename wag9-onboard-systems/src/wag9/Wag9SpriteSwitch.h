#pragma once

#include <QLabel>
#include <QMouseEvent>
#include <QPair>
#include <QPixmap>
#include <QStringList>
#include <QTimer>
#include <QVector>

enum class SwitchActuation
{
    Cycle,
    Lamp,
    Choose,
    Indicator,
    PushIn,
    Reset,
    Momentary,
    Lever
};

// Click sounds, taken from the Class80 and Class158 fault stations.
inline const QString kSoundBreaker = QStringLiteral(":/Wag9/fs/sounds/Breaker.wav");
inline const QString kSoundRotary = QStringLiteral(":/Wag9/fs/sounds/Rotary.wav");
inline const QString kSoundCockOpen = QStringLiteral(":/Wag9/fs/sounds/CockOpen.wav");
inline const QString kSoundCockClose = QStringLiteral(":/Wag9/fs/sounds/CockClose.wav");
inline const QString kSoundKeyTurn = QStringLiteral(":/Wag9/fs/sounds/KeyTurn.wav");
inline const QString kSoundButtonPress = QStringLiteral(":/Wag9/fs/sounds/ButtonPress.wav");
inline const QString kSoundButtonRelease = QStringLiteral(":/Wag9/fs/sounds/ButtonRelease.wav");
inline const QString kSoundMicroswitch = QStringLiteral(":/Wag9/fs/sounds/Microswitch.wav");
inline const QString kSoundHandlePull = QStringLiteral(":/Wag9/fs/sounds/HandlePull.wav");
inline const QString kSoundHandlePush = QStringLiteral(":/Wag9/fs/sounds/HandlePush.wav");

class Wag9SpriteSwitch : public QLabel
{
    Q_OBJECT

    public:
        explicit Wag9SpriteSwitch(const QStringList& frames, int initial,
            const QPoint& center, QWidget* parent,
            SwitchActuation actuation = SwitchActuation::Cycle, qreal scale = 1);
        virtual ~Wag9SpriteSwitch() override = default;

        int position() const;
        int pressCount() const;
        bool isClickable() const { return m_actuation != SwitchActuation::Indicator; }
        void setPosition(int frame);
        void setChoices(const QVector<QPair<QString, int>>& choices);

        // Sound of a click that brings the control to frame N: sounds[N], or the last one
        // when the list is shorter. One sound fits every frame; {close, open} fits a cock.
        void setSounds(const QStringList& sounds);
        void setReleaseSound(const QString& sound);

    protected:
        void mousePressEvent(QMouseEvent* event) override;
        void mouseReleaseEvent(QMouseEvent* event) override;

    private:
        void applyFrame();
        void stepAnimation();
        void playSound(int frame) const;

        int m_index = 0;
        int m_target = 0;
        int m_pressCount = 0;
        bool m_on = false;
        QPoint m_center;
        QVector<QPixmap> m_frames;
        SwitchActuation m_actuation = SwitchActuation::Cycle;
        QVector<QPair<QString, int>> m_choices;
        QStringList m_sounds;
        QString m_releaseSound;
        QTimer m_animation;
};

QStringList framesOf(const QString& folder, const QString& sprite, int frameCount);

Wag9SpriteSwitch* addSwitch(QWidget* parent, const QStringList& frames, int initial, int x, int y,
    const QString& name = {}, SwitchActuation actuation = SwitchActuation::Cycle, qreal scale = 1);