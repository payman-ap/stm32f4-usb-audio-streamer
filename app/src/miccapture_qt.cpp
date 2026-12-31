#include "miccapture.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSource>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QMediaDevices>
#include <QTimer>

#include <vector>

// Lives on the main thread, like Qt's own sound classes.
struct MicCapture::Private : QObject
{
    explicit Private(Handler h) : handler(std::move(h))
    {
        connect(&devices, &QMediaDevices::audioInputsChanged, this, &Private::check);
        connect(&timer, &QTimer::timeout, this, &Private::check);
        timer.start(250);
        check();
    }
    ~Private() override { stop(); }

    static QAudioDevice findBoard()
    {
        // Linux may describe the board as "Audio Speaker", a name from its own USB database
        for (const QAudioDevice &device : QMediaDevices::audioInputs()) {
            const bool match = device.id().contains("STM32F4_Audio_Streamer") || device.description().contains("STM32F4 Audio Streamer");
            if (match && !device.id().endsWith(".monitor")) return device; // .monitor: what its speaker plays
        }
        return {};
    }

    // A new number each time the board is connected, 0 if it is not connected
    static int connectionNumber()
    {
#ifdef Q_OS_LINUX
        const QDir usb("/sys/bus/usb/devices");
        const auto read = [&usb](const QString &name) {
            QFile file(usb.filePath(name));
            return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed() : QByteArray();
        };
        for (const QString &device : usb.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (read(device + "/idVendor") == "0483" && read(device + "/idProduct") == "5730") return read(device + "/devnum").toInt();
        return 0;
#else
        return 1;
#endif
    }

    // When the board is unplugged, Linux continues the recording with another microphone and
    // does not go back. Qt does not notice a short interruption, but the number changes. Then
    // wait until the sound system knows the board again.
    void check()
    {
        const int number = connectionNumber();
        if (number != connection) {
            stop();
            connection = number;
            connected.start();
        }
        if (connection == 0 || (connected.isValid() && connected.elapsed() < 1500)) return;

        const QAudioDevice device = findBoard();
        if (source && (device.isNull() || device.id() != id || source->error() != QAudio::NoError || ++quiet > 8)) stop();
        if (source || device.isNull()) return;

        QAudioFormat format;
        format.setSampleRate(SampleRate);
        format.setChannelCount(1);
        format.setSampleFormat(QAudioFormat::Float);
        id = device.id();
        quiet = 0;
        source = std::make_unique<QAudioSource>(device, format);
        source->setBufferSize(SampleRate / 10 * int(sizeof(float)));
        stream = source->start();
        if (stream) connect(stream, &QIODevice::readyRead, this, &Private::receive);
        else stop();
    }

    void receive()
    {
        for (;;) {
            const qint64 bytes = stream->read(reinterpret_cast<char *>(buffer.data()), qint64(buffer.size() * sizeof(float)));
            if (bytes <= 0) return;
            quiet = 0;
            running = true;
            handler(buffer.data(), size_t(bytes) / sizeof(float));
        }
    }

    void stop()
    {
        running = false;
        if (stream) stream->disconnect(this);
        stream = nullptr;
        if (source) source->stop();
        source.reset();
    }

    Handler handler;
    QMediaDevices devices;
    QTimer timer;
    std::unique_ptr<QAudioSource> source;
    QIODevice *stream = nullptr; // belongs to source
    QByteArray id;
    int connection = connectionNumber();
    QElapsedTimer connected; // since the board came back
    int quiet = 0; // checks since the last sound
    bool running = false;
    std::vector<float> buffer = std::vector<float>(4800);
};

MicCapture::MicCapture(Handler handler) : d(std::make_unique<Private>(std::move(handler))) {}
MicCapture::~MicCapture() = default;
bool MicCapture::running() const { return d->running; }
bool MicCapture::raw() const { return true; }
