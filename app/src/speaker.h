// Volume of the board's sound output: the same value as the volume control of the system, which
// sends it to the board. speaker_windows.cpp, and speaker_pactl.cpp for Linux.
#pragma once
#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <memory>

class Speaker : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY changed) // 0 to 1, like the system shows it
    Q_PROPERTY(double db READ db NOTIFY changed)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY changed)
    Q_PROPERTY(bool isDefault READ isDefault NOTIFY changed) // the system plays sound here

public:
    explicit Speaker(QObject *parent = nullptr);
    ~Speaker() override;
    bool available() const { return m_state.available; }
    double volume() const { return m_state.volume; }
    double db() const { return m_state.db; }
    bool muted() const { return m_state.muted; }
    bool isDefault() const { return m_state.isDefault; }
    void setVolume(double v);
    void setMuted(bool on);

signals:
    void changed();

private:
    struct State
    {
        bool available = false, muted = false, isDefault = false;
        float volume = 0, db = -60;
        bool operator==(const State &) const = default;
    };
    struct Device;
    void poll();
    std::unique_ptr<Device> m_device;
    State m_state;
    QTimer m_timer;
};
