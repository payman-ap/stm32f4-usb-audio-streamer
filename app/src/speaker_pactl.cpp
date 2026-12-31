// For Linux: uses the program pactl, which works with PipeWire and with PulseAudio.
#include "speaker.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <algorithm>
#include <cmath>
#include <optional>

struct Speaker::Device
{
    QProcess reader, writer;
    QString name;                 // of the board's output, empty if it is not connected
    std::optional<double> volume; // still to be set
    std::optional<bool> muted;
    bool outdated = false;        // something was set while the reader was running

    void write()
    {
        if (name.isEmpty() || writer.state() != QProcess::NotRunning) return;
        if (volume) writer.start("pactl", {"set-sink-volume", name, QString::number(std::lround(*volume * 100)) + "%"});
        else if (muted) writer.start("pactl", {"set-sink-mute", name, *muted ? "1" : "0"});
        else return;
        if (volume) volume.reset();
        else muted.reset();
        outdated = true;
    }
};

Speaker::Speaker(QObject *parent) : QObject(parent), m_device(std::make_unique<Device>())
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert("LC_ALL", "C"); // numbers with a point
    m_device->reader.setProcessEnvironment(environment);
    m_device->writer.setProcessEnvironment(environment);

    connect(&m_device->reader, &QProcess::finished, this, [this] {
        // First line: name of the default output. Then a list with all outputs.
        const QByteArray output = m_device->reader.readAllStandardOutput();
        const qsizetype line = output.indexOf('\n');
        const QString defaultName = QString::fromUtf8(output.left(std::max<qsizetype>(line, 0))).trimmed();
        State now;
        m_device->name.clear();
        for (const QJsonValue &value : QJsonDocument::fromJson(output.mid(line + 1)).array()) {
            const QJsonObject sink = value.toObject();
            const QString name = sink["name"].toString();
            if (!name.contains("STM32F4_Audio_Streamer") && !sink["description"].toString().contains("STM32F4 Audio Streamer")) continue;
            m_device->name = name;
            now.available = true;
            now.muted = sink["mute"].toBool();
            now.isDefault = name == defaultName;
            const QJsonObject channels = sink["volume"].toObject();
            if (!channels.isEmpty()) {
                const QJsonObject channel = channels.begin()->toObject();
                now.volume = std::min(1.0f, channel["value_percent"].toString().remove('%').toFloat() / 100);
                bool ok = false;
                const float db = channel["db"].toString().remove(" dB").toFloat(&ok);
                now.db = ok && std::isfinite(db) ? db : -100.0f;
            }
            break;
        }
        const bool writing = m_device->writer.state() != QProcess::NotRunning || m_device->volume || m_device->muted;
        if (std::exchange(m_device->outdated, writing) || writing) { // older than what was set here
            m_timer.start(50);
            return;
        }
        m_timer.start(1000);
        if (now == m_state) return;
        m_state = now;
        emit changed();
    });
    connect(&m_device->writer, &QProcess::finished, this, [this] {
        m_device->write();
        if (m_device->writer.state() == QProcess::NotRunning) poll(); // show the result at once
    });
    connect(&m_timer, &QTimer::timeout, this, &Speaker::poll);
    poll();
}

Speaker::~Speaker()
{
    for (QProcess *process : {&m_device->reader, &m_device->writer}) {
        process->disconnect(this);
        process->waitForFinished(500);
    }
}

void Speaker::poll()
{
    if (m_device->reader.state() != QProcess::NotRunning) return;
    m_device->outdated = m_device->writer.state() != QProcess::NotRunning;
    m_device->reader.start("sh", {"-c", "pactl get-default-sink; pactl -f json list sinks"});
}

void Speaker::setVolume(double v)
{
    if (!m_state.available) return;
    m_state.volume = float(std::clamp(v, 0.0, 1.0));
    m_device->volume = m_state.volume; // only the newest value counts while a slider moves
    m_device->write();
    emit changed();
}

void Speaker::setMuted(bool on)
{
    if (!m_state.available) return;
    m_state.muted = on;
    m_device->muted = on;
    m_device->write();
    emit changed();
}
