#include "speaker.h"
#include "endpoint.h"

#include <endpointvolume.h>
#include <algorithm>
#include <cwchar>

using Microsoft::WRL::ComPtr;

struct Speaker::Device
{
    ComPtr<IMMDevice> device;
    ComPtr<IAudioEndpointVolume> volume;
};

namespace {
bool isDefaultOutput(IMMDevice *device)
{
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDevice> current;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))
        || FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &current)))
        return false;
    LPWSTR a = nullptr, b = nullptr;
    const bool same = SUCCEEDED(device->GetId(&a)) && SUCCEEDED(current->GetId(&b)) && std::wcscmp(a, b) == 0;
    CoTaskMemFree(a);
    CoTaskMemFree(b);
    return same;
}
} // namespace

Speaker::Speaker(QObject *parent) : QObject(parent)
{
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); // Qt has usually done this already
    connect(&m_timer, &QTimer::timeout, this, &Speaker::poll);
    poll();
}

Speaker::~Speaker()
{
    m_device.reset();
    CoUninitialize();
}

// The volume can also change in Windows or with the keyboard, so it is read regularly.
void Speaker::poll()
{
    if (!m_device) {
        auto found = std::make_unique<Device>();
        found->device = findBoardEndpoint(eRender);
        if (found->device
            && SUCCEEDED(found->device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, &found->volume)))
            m_device = std::move(found);
    }
    State now;
    if (m_device) {
        BOOL muted = FALSE;
        DWORD state = 0;
        if (SUCCEEDED(m_device->device->GetState(&state)) && state == DEVICE_STATE_ACTIVE
            && SUCCEEDED(m_device->volume->GetMasterVolumeLevelScalar(&now.volume))
            && SUCCEEDED(m_device->volume->GetMasterVolumeLevel(&now.db))
            && SUCCEEDED(m_device->volume->GetMute(&muted))) {
            now.available = true;
            now.muted = muted;
            now.isDefault = isDefaultOutput(m_device->device.Get());
        } else {
            m_device.reset(); // unplugged
            now = State();
        }
    }
    m_timer.start(now.available ? 250 : 1000);
    if (now == m_state) return;
    m_state = now;
    emit changed();
}

void Speaker::setVolume(double v)
{
    if (m_device) m_device->volume->SetMasterVolumeLevelScalar(float(std::clamp(v, 0.0, 1.0)), nullptr);
    poll();
}

void Speaker::setMuted(bool on)
{
    if (m_device) m_device->volume->SetMute(on, nullptr);
    poll();
}
