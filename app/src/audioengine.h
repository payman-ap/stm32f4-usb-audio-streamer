// Sound in the app: live spectrum and waveform, listening on a PC output, and a short
// recording to listen to afterwards.
#pragma once
#include "miccapture.h"
#include "spscring.h"

#include <QAudioSink>
#include <QIODevice>
#include <QMediaDevices>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <memory>
#include <span>
#include <vector>

class AudioEngine : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(bool raw READ raw NOTIFY stateChanged)
    Q_PROPERTY(bool listening READ listening WRITE setListening NOTIFY stateChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged) // 0 to 1
    Q_PROPERTY(QStringList outputs READ outputs NOTIFY outputsChanged)
    Q_PROPERTY(int outputIndex READ outputIndex WRITE setOutputIndex NOTIFY outputsChanged)
    Q_PROPERTY(TakeState takeState READ takeState NOTIFY takeChanged)
    Q_PROPERTY(double takeProgress READ takeProgress NOTIFY takeChanged)
    Q_PROPERTY(bool hasTake READ hasTake NOTIFY takeChanged)

public:
    enum TakeState { Idle, Recording, Playing };
    Q_ENUM(TakeState)
    static constexpr int FftSize = 4096;
    static constexpr int Bars = 120;
    static constexpr double MinHz = 50, MaxHz = 20000;

    explicit AudioEngine(QObject *parent = nullptr);
    ~AudioEngine() override;

    bool running() const { return m_wasRunning; }
    bool raw() const { return m_capture.raw(); }
    bool listening() const { return m_listening; }
    void setListening(bool on);
    double volume() const { return m_volume; }
    void setVolume(double v);
    QStringList outputs() const;
    int outputIndex() const;
    void setOutputIndex(int index);
    TakeState takeState() const { return m_takeState; }
    double takeProgress() const;
    bool hasTake() const { return m_takeState != Recording && !m_take.empty(); }

    Q_INVOKABLE void recordTake(); // 5 s, then plays it
    Q_INVOKABLE void playTake();
    Q_INVOKABLE void stopTake();

    // dBFS per bar, from MinHz to MaxHz on a logarithmic axis; a full-scale sine reads 0
    const std::vector<float> &spectrumDb() const { return m_barsDb; }
    // The newest FftSize samples, oldest first
    const std::vector<float> &recent() const { return m_recent; }

signals:
    void stateChanged();
    void volumeChanged();
    void outputsChanged();
    void takeChanged();
    void updated();

private:
    void tick();
    void analyse();
    void updateSink();
    void fillOutput(std::span<float> out, int channels); // sound card thread

    QMediaDevices m_devices;
    QByteArray m_outputId; // empty = default of the system
    std::unique_ptr<QIODevice> m_pull; // only for Qt before 6.11
    std::unique_ptr<QAudioSink> m_sink;
    std::atomic<float> m_gain{0.5f};
    double m_volume = 0.5;
    bool m_listening = false, m_wasRunning = false;

    TakeState m_takeState = Idle;
    std::vector<float> m_take;
    std::atomic<size_t> m_takePosition{0};
    bool m_sinkPlaysTake = false;

    std::vector<float> m_recent, m_window, m_barsDb;
    std::vector<float> m_scratch;

    SpscRing m_forDisplay{1 << 15}, m_forListening{1 << 13};
    std::atomic<bool> m_wantListening{false};
    QTimer m_timer;
    MicCapture m_capture; // last: its thread uses the members above
};
