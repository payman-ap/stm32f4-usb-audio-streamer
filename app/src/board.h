// The board's settings and status, over its USB control channel (firmware/src/usb_control.h).
// A worker thread talks to the board, so that the window never waits for USB.
#pragma once
#include "equaliser.h" // from the firmware
#include <QList>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <array>
#include <atomic>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

class Board : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(bool noAccess READ noAccess NOTIFY connectedChanged) // connected, but this user may not control it

    // Settings: see firmware/src/settings.h
    Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY settingsChanged)
    Q_PROPERTY(int angle READ angle WRITE setAngle NOTIFY settingsChanged)
    Q_PROPERTY(int front READ front WRITE setFront NOTIFY settingsChanged)
    Q_PROPERTY(int trim READ trim WRITE setTrim NOTIFY settingsChanged) // 0.1 dB
    Q_PROPERTY(int gain READ gain WRITE setGain NOTIFY settingsChanged)
    Q_PROPERTY(int mute READ mute WRITE setMute NOTIFY settingsChanged)
    Q_PROPERTY(int monitor READ monitor WRITE setMonitor NOTIFY settingsChanged)
    Q_PROPERTY(int noise READ noise WRITE setNoise NOTIFY settingsChanged) // dB, 0 = off
    Q_PROPERTY(int voice READ voice WRITE setVoice NOTIFY settingsChanged) // see qml/Voices.qml
    Q_PROPERTY(int soundLevel READ soundLevel WRITE setSoundLevel NOTIFY settingsChanged) // percent
    Q_PROPERTY(int test READ test WRITE setTest NOTIFY settingsChanged)

    Q_PROPERTY(int eqOn READ eqOn WRITE setEqOn NOTIFY settingsChanged)
    Q_PROPERTY(QList<int> eq READ eq NOTIFY settingsChanged) // dB per band

    // Status, about 20 times per second. Levels in dBFS (RMS), loads in percent.
    Q_PROPERTY(double mic1Db READ mic1Db NOTIFY statusChanged)
    Q_PROPERTY(double mic2Db READ mic2Db NOTIFY statusChanged)
    Q_PROPERTY(double outDb READ outDb NOTIFY statusChanged)
    Q_PROPERTY(double limiterDb READ limiterDb NOTIFY statusChanged)
    Q_PROPERTY(double cpuLoad READ cpuLoad NOTIFY statusChanged)
    Q_PROPERTY(double dspLoad READ dspLoad NOTIFY statusChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY statusChanged) // the PC sends sound
    Q_PROPERTY(double playLeftDb READ playLeftDb NOTIFY statusChanged)
    Q_PROPERTY(double playRightDb READ playRightDb NOTIFY statusChanged)
    Q_PROPERTY(int problems READ problems NOTIFY statusChanged) // lost blocks and packets

    // Soundboard
    Q_PROPERTY(QStringList sounds READ sounds NOTIFY soundsChanged) // names, from the board
    Q_PROPERTY(int sound READ sound NOTIFY statusChanged)           // playing now; -1: none
    Q_PROPERTY(double soundProgress READ soundProgress NOTIFY statusChanged) // 0 to 1

    // Presets, from the board: {name, ready, values}. An empty name is a free place. `ready` ones
    // are part of the firmware. values: those of voice, noise, sounds, mode, angle, gain, eqOn
    // and eq that the preset sets.
    Q_PROPERTY(QVariantList presets READ presets NOTIFY presetsChanged)
    Q_PROPERTY(QList<int> matchingPresets READ matchingPresets NOTIFY matchingPresetsChanged) // the settings are like this now

    // Matching the microphones: 0 to 1 while measuring, otherwise -1
    Q_PROPERTY(double matchProgress READ matchProgress NOTIFY matchProgressChanged)

public:
    enum Setting { Mode, Angle, Front, Trim, Gain, Mute, Monitor, Test, Noise, Voice, SoundLevel, EqOn, Eq,
                   SettingCount = Eq + EQ_BANDS };
    enum ModeValue { Mic1, Mic2, Beam, Directional };
    Q_ENUM(ModeValue)
    enum TestValue { TestOff, TestCounter, TestTone };
    Q_ENUM(TestValue)

    explicit Board(QObject *parent = nullptr);
    ~Board() override;

    bool connected() const { return m_connected; }
    bool noAccess() const { return m_noAccess; }
    int mode() const { return m_settings[Mode]; }
    int angle() const { return m_settings[Angle]; }
    int front() const { return m_settings[Front]; }
    int trim() const { return m_settings[Trim]; }
    int gain() const { return m_settings[Gain]; }
    int mute() const { return m_settings[Mute]; }
    int monitor() const { return m_settings[Monitor]; }
    int test() const { return m_settings[Test]; }
    void setMode(int v) { set(Mode, v); }
    void setAngle(int v) { set(Angle, v); }
    void setFront(int v) { set(Front, v); }
    void setTrim(int v) { set(Trim, v); }
    void setGain(int v) { set(Gain, v); }
    void setMute(int v) { set(Mute, v); }
    void setMonitor(int v) { set(Monitor, v); }
    int noise() const { return m_settings[Noise]; }
    void setNoise(int v) { set(Noise, v); }
    int voice() const { return m_settings[Voice]; }
    void setVoice(int v) { set(Voice, v); }
    int soundLevel() const { return m_settings[SoundLevel]; }
    void setSoundLevel(int v) { set(SoundLevel, v); }
    int eqOn() const { return m_settings[EqOn]; }
    void setEqOn(int v) { set(EqOn, v); }
    QList<int> eq() const { return {m_settings.begin() + Eq, m_settings.end()}; }
    Q_INVOKABLE void setEqBand(int band, int gainDb);
    void setTest(int v) { set(Test, v); }

    double mic1Db() const { return m_status.mic1; }
    double mic2Db() const { return m_status.mic2; }
    double outDb() const { return m_status.out; }
    double limiterDb() const { return m_status.limiter; }
    double cpuLoad() const { return m_status.cpu; }
    double dspLoad() const { return m_status.dsp; }
    bool playing() const { return m_status.playing; }
    double playLeftDb() const { return m_status.playLeft; }
    double playRightDb() const { return m_status.playRight; }
    double speakerVolumeDb() const { return m_status.speakerVolume; } // as the board received it
    bool speakerMuted() const { return m_status.speakerMuted; }
    int problems() const { return m_status.problems; }
    QStringList sounds() const { return m_sounds; }
    int sound() const { return m_status.sound; }
    double soundProgress() const { return m_status.soundProgress; }
    Q_INVOKABLE void playSound(int number); // from 0; -1 stops
    QVariantList presets() const;
    QList<int> matchingPresets() const { return m_matching; }
    Q_INVOKABLE void usePreset(int number);
    Q_INVOKABLE void savePreset(int number, const QString &name); // the current settings
    Q_INVOKABLE void deletePreset(int number);
    double matchProgress() const { return m_matchProgress; }

    // Makes both microphones equally loud, from 3 s of sound that reaches both alike.
    Q_INVOKABLE void matchMicrophones();

signals:
    void connectedChanged();
    void settingsChanged();
    void statusChanged();
    void soundsChanged();
    void presetsChanged();
    void matchingPresetsChanged();
    void matchProgressChanged();
    void matchFinished(double correctionDb);

private:
    using Values = std::array<int, SettingCount>;
    struct Preset
    {
        QString name;
        bool ready = false;
        Values values{}; // PresetKeep: stays as it is
        bool operator==(const Preset &) const = default;
    };
    struct Status
    {
        double mic1 = -130, mic2 = -130, out = -130, limiter = 0, dsp = 0, cpu = 0;
        double playLeft = -130, playRight = -130, speakerVolume = 0;
        bool playing = false, speakerMuted = false;
        int problems = 0, sound = -1;
        double soundProgress = 0;
    };

    void set(Setting id, int value);
    void run(); // worker thread
    void applySettings(const Values &values, unsigned writesSeen);
    void applyStatus(const Status &status);
    void applyPresets(const std::vector<Preset> &presets);
    void findMatching();
    void command(int code, int number, const QByteArray &text = {});

    bool m_connected = false, m_noAccess = false;
    Values m_settings{};
    Status m_status;
    QStringList m_sounds;
    std::vector<Preset> m_presets;
    QList<int> m_matching;
    double m_matchProgress = -1;
    int m_matchCount = 0;
    double m_matchSum = 0;

    std::mutex m_mutex; // protects the three below
    std::map<int, int> m_toWrite;
    std::vector<std::array<unsigned char, 64>> m_commands; // reports, sent after m_toWrite
    unsigned m_writes = 0; // counts changes made here, to ignore older values from the board
    std::atomic<bool> m_stop{false};
    std::thread m_thread;
};
