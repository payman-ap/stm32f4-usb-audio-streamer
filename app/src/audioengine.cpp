#include "audioengine.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QSettings>
#include <algorithm>
#include <cmath>
#include <complex>
#include <functional>
#include <numbers>

namespace {
constexpr int TakeSamples = 5 * MicCapture::SampleRate;
constexpr size_t ListenTarget = 960;  // 20 ms kept ready for the sound card
constexpr size_t ListenLimit = 2880;  // more than 60 ms waiting: jump ahead

// In place, length a power of two, exp(-j) convention without scaling, like NumPy
void fft(std::vector<std::complex<float>> &x)
{
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(x[i], x[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double step = -2.0 * std::numbers::pi / double(len);
        for (size_t k = 0; k < len / 2; ++k) {
            const std::complex<float> w(float(std::cos(step * double(k))), float(std::sin(step * double(k))));
            for (size_t i = k; i < n; i += len) {
                const auto a = x[i], b = x[i + len / 2] * w;
                x[i] = a + b;
                x[i + len / 2] = a - b;
            }
        }
    }
}

#if QT_VERSION < QT_VERSION_CHECK(6, 11, 0) || defined(STREAMER_PORTABLE_AUDIO)
#define STREAMER_PULL
// Older Qt fetches the sound from a QIODevice instead of calling a function
class PullDevice : public QIODevice
{
public:
    explicit PullDevice(std::function<void(std::span<float>)> fill) : m_fill(std::move(fill)) { open(ReadOnly); }
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override { return 1 << 20; } // never ends
    bool seek(qint64) override { return false; } // Qt tries it, and the original prints a warning

protected:
    qint64 readData(char *data, qint64 bytes) override
    {
        const size_t samples = size_t(bytes) / (2 * sizeof(float)) * 2; // whole stereo frames
        m_fill({reinterpret_cast<float *>(data), samples});
        return qint64(samples * sizeof(float));
    }
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    std::function<void(std::span<float>)> m_fill;
};
#endif
} // namespace

AudioEngine::AudioEngine(QObject *parent)
    : QObject(parent), m_recent(FftSize, 0.0f), m_window(FftSize), m_barsDb(Bars, -140.0f), m_scratch(1 << 15),
      m_capture([this](const float *samples, size_t count) {
          m_forDisplay.write(samples, count);
          if (m_wantListening.load(std::memory_order_relaxed)) m_forListening.write(samples, count);
      })
{
    double sum = 0;
    for (int i = 0; i < FftSize; ++i) {
        m_window[i] = float(0.5 - 0.5 * std::cos(2 * std::numbers::pi * i / FftSize));
        sum += m_window[i];
    }
    for (float &w : m_window) w *= float(2.0 / sum); // a full-scale sine gives magnitude 1

    QSettings settings;
    m_outputId = settings.value("listen/output").toByteArray();
    setVolume(settings.value("listen/volume", 0.5).toDouble());

    connect(&m_devices, &QMediaDevices::audioOutputsChanged, this, [this] {
        updateSink();
        emit outputsChanged();
    });
    connect(&m_timer, &QTimer::timeout, this, &AudioEngine::tick);
    m_timer.start(33);
}

AudioEngine::~AudioEngine()
{
    if (m_sink) m_sink->stop();
}

void AudioEngine::setListening(bool on)
{
    if (on == m_listening) return;
    m_listening = on;
    updateSink();
    emit stateChanged();
}

void AudioEngine::setVolume(double v)
{
    m_volume = std::clamp(v, 0.0, 1.0);
    m_gain = float(m_volume * m_volume * 2.0); // finer steps when quiet, up to +6 dB
    QSettings().setValue("listen/volume", m_volume);
    emit volumeChanged();
}

QStringList AudioEngine::outputs() const
{
    QStringList names{tr("Default of this computer")};
    for (const QAudioDevice &d : QMediaDevices::audioOutputs()) names << d.description();
    return names;
}

int AudioEngine::outputIndex() const
{
    const auto devices = QMediaDevices::audioOutputs();
    for (int i = 0; i < devices.size(); ++i)
        if (devices[i].id() == m_outputId) return i + 1;
    return 0;
}

void AudioEngine::setOutputIndex(int index)
{
    const auto devices = QMediaDevices::audioOutputs();
    m_outputId = index >= 1 && index <= devices.size() ? devices[index - 1].id() : QByteArray();
    QSettings().setValue("listen/output", m_outputId);
    updateSink();
    emit outputsChanged();
}

// Opens or closes the sound card, depending on what should be heard. A recording mutes
// live listening, so that loudspeakers do not end up in it.
void AudioEngine::updateSink()
{
    if (m_sink) m_sink->stop();
    m_sink.reset();
    m_wantListening = false;

    m_sinkPlaysTake = m_takeState == Playing;
    if (!m_sinkPlaysTake && !(m_listening && m_takeState == Idle)) return;

    QAudioDevice device = QMediaDevices::defaultAudioOutput();
    for (const QAudioDevice &d : QMediaDevices::audioOutputs())
        if (d.id() == m_outputId) device = d;
    if (device.isNull()) return;
    QAudioFormat format;
    format.setSampleRate(MicCapture::SampleRate);
    format.setSampleFormat(QAudioFormat::Float);
    format.setChannelCount(2);

    m_forListening.skip(m_forListening.available()); // no sound card thread is reading now
    m_wantListening = !m_sinkPlaysTake;
    m_sink = std::make_unique<QAudioSink>(device, format);
#ifdef STREAMER_PULL
    m_sink->setBufferSize(2880 * format.bytesPerFrame());
    m_pull = std::make_unique<PullDevice>([this](std::span<float> out) { fillOutput(out, 2); });
    m_sink->start(m_pull.get());
#else
    m_sink->setBufferFrameCount(960);
    m_sink->start([this](QSpan<float> out) { fillOutput({out.data(), size_t(out.size())}, 2); });
#endif
}

void AudioEngine::fillOutput(std::span<float> out, int channels)
{
    const float gain = m_gain.load(std::memory_order_relaxed);
    const size_t frames = size_t(out.size()) / channels;

    if (m_sinkPlaysTake) {
        size_t p = m_takePosition.load(std::memory_order_relaxed);
        for (size_t i = 0; i < frames; ++i, ++p) {
            const float v = p < m_take.size() ? std::clamp(m_take[p] * gain, -1.0f, 1.0f) : 0.0f;
            for (int c = 0; c < channels; ++c) out[i * channels + c] = v;
        }
        m_takePosition.store(std::min(p, m_take.size()), std::memory_order_relaxed);
        return;
    }

    const size_t waiting = m_forListening.available();
    if (waiting > ListenLimit + frames) m_forListening.skip(waiting - ListenTarget - frames);
    if (waiting < frames) { // starting, or the board's clock is slower: wait for a small reserve
        std::fill(out.begin(), out.end(), 0.0f);
        return;
    }
    for (size_t i = 0; i < frames; ++i) {
        float v = 0;
        m_forListening.read(&v, 1);
        v = std::clamp(v * gain, -1.0f, 1.0f);
        for (int c = 0; c < channels; ++c) out[i * channels + c] = v;
    }
}

double AudioEngine::takeProgress() const
{
    if (m_takeState == Recording) return double(m_take.size()) / TakeSamples;
    if (m_takeState == Playing && !m_take.empty()) return double(m_takePosition) / double(m_take.size());
    return 0;
}

void AudioEngine::recordTake()
{
    if (!m_wasRunning) return;
    m_takeState = Recording;
    updateSink(); // stops playing before the samples are deleted
    m_take.clear();
    m_take.reserve(TakeSamples);
    emit takeChanged();
}

void AudioEngine::playTake()
{
    if (m_take.empty()) return;
    m_takePosition = 0;
    m_takeState = Playing;
    updateSink();
    emit takeChanged();
}

void AudioEngine::stopTake()
{
    m_takeState = Idle;
    updateSink();
    emit takeChanged();
}

void AudioEngine::tick()
{
    const bool runs = m_capture.running();
    if (runs != m_wasRunning) {
        m_wasRunning = runs;
        if (!runs) {
            std::fill(m_recent.begin(), m_recent.end(), 0.0f);
            if (m_takeState == Recording) stopTake();
        }
        emit stateChanged();
    }

    const size_t count = m_forDisplay.read(m_scratch.data(), m_scratch.size());
    if (m_takeState == Recording) {
        const size_t missing = TakeSamples - m_take.size();
        m_take.insert(m_take.end(), m_scratch.begin(), m_scratch.begin() + std::min(count, missing));
        if (m_take.size() == size_t(TakeSamples)) playTake();
        else emit takeChanged();
    } else if (m_takeState == Playing) {
        if (m_takePosition >= m_take.size()) stopTake();
        else emit takeChanged();
    }

    if (count >= FftSize) {
        std::copy(m_scratch.begin() + count - FftSize, m_scratch.begin() + count, m_recent.begin());
    } else if (count > 0) {
        std::move(m_recent.begin() + count, m_recent.end(), m_recent.begin());
        std::copy(m_scratch.begin(), m_scratch.begin() + count, m_recent.end() - count);
    }
    analyse();
    emit updated();
}

void AudioEngine::analyse()
{
    static std::vector<std::complex<float>> x(FftSize);
    for (int i = 0; i < FftSize; ++i) x[i] = m_recent[i] * m_window[i];
    fft(x);

    const double binHz = double(MicCapture::SampleRate) / FftSize;
    const double ratio = std::log(MaxHz / MinHz) / Bars;
    for (int b = 0; b < Bars; ++b) {
        const double from = MinHz * std::exp(ratio * b) / binHz, to = MinHz * std::exp(ratio * (b + 1)) / binHz;
        const int first = std::max(1, int(std::lround(from)));
        const int last = std::max(first, int(std::lround(to)) - 1);
        float power = 0;
        for (int k = first; k <= last; ++k) power = std::max(power, std::norm(x[k]));
        const float db = 10.0f * std::log10(power + 1e-14f);
        m_barsDb[b] = std::max(db, m_barsDb[b] - 1.8f); // rises at once, falls slowly
    }
}
