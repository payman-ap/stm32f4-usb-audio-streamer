#include "miccapture.h"
#include "endpoint.h"

#include <windows.h>
#include <audioclient.h>
#include <avrt.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {
ComPtr<IAudioClient2> openClient(IMMDevice *device, bool raw, HANDLE event)
{
    ComPtr<IAudioClient2> client;
    if (FAILED(device->Activate(__uuidof(IAudioClient2), CLSCTX_ALL, nullptr, &client))) return {};
    if (raw) {
        AudioClientProperties properties{};
        properties.cbSize = sizeof(properties);
        properties.eCategory = AudioCategory_Other;
        properties.Options = AUDCLNT_STREAMOPTIONS_RAW;
        if (FAILED(client->SetClientProperties(&properties))) return {};
    }
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = 1;
    format.nSamplesPerSec = MicCapture::SampleRate;
    format.wBitsPerSample = 32;
    format.nBlockAlign = 4;
    format.nAvgBytesPerSec = 4 * MicCapture::SampleRate;
    const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM
                        | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, &format, nullptr))) return {};
    if (FAILED(client->SetEventHandle(event))) return {};
    return client;
}
} // namespace

struct MicCapture::Private
{
    explicit Private(Handler h) : m_handler(std::move(h)), m_thread([this] { run(); }) {}
    ~Private()
    {
        m_stop = true;
        m_thread.join();
    }
    void run();
    void record();

    Handler m_handler;
    std::atomic<bool> m_stop{false}, m_running{false}, m_raw{false};
    std::thread m_thread; // last: it uses the members above
};

MicCapture::MicCapture(Handler handler) : d(std::make_unique<Private>(std::move(handler))) {}
MicCapture::~MicCapture() = default;
bool MicCapture::running() const { return d->m_running; }
bool MicCapture::raw() const { return d->m_raw; }

void MicCapture::Private::run()
{
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    while (!m_stop) {
        record(); // returns when the board is unplugged
        m_running = false;
        for (int i = 0; i < 10 && !m_stop; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    CoUninitialize();
}

void MicCapture::Private::record()
{
    const ComPtr<IMMDevice> device = findBoardEndpoint(eCapture);
    if (!device) return;
    const HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!event) return;

    bool raw = true;
    ComPtr<IAudioClient2> client = openClient(device.Get(), true, event);
    if (!client) {
        raw = false;
        client = openClient(device.Get(), false, event);
    }
    ComPtr<IAudioCaptureClient> capture;
    if (client && SUCCEEDED(client->GetService(IID_PPV_ARGS(&capture))) && SUCCEEDED(client->Start())) {
        DWORD task = 0;
        const HANDLE priority = AvSetMmThreadCharacteristicsW(L"Audio", &task);
        std::vector<float> silence(SampleRate / 10, 0.0f);
        m_raw = raw;
        m_running = true;
        bool ok = true;
        while (ok && !m_stop) {
            if (WaitForSingleObject(event, 500) != WAIT_OBJECT_0) {
                UINT32 unused;
                ok = SUCCEEDED(client->GetCurrentPadding(&unused)); // fails when unplugged
                continue;
            }
            UINT32 packet = 0;
            while (ok && (ok = SUCCEEDED(capture->GetNextPacketSize(&packet))) && packet > 0) {
                BYTE *data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                ok = SUCCEEDED(capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr));
                if (!ok) break;
                if (flags & AUDCLNT_BUFFERFLAGS_SILENT)
                    m_handler(silence.data(), std::min<size_t>(frames, silence.size()));
                else
                    m_handler(reinterpret_cast<const float *>(data), frames);
                ok = SUCCEEDED(capture->ReleaseBuffer(frames));
            }
        }
        client->Stop();
        if (priority) AvRevertMmThreadCharacteristics(priority);
    }
    CloseHandle(event);
}
