#include <windows.h>
#include <initguid.h> // makes the next headers define their constants here
#include "endpoint.h"
#include <functiondiscoverykeys_devpkey.h>

#include <cwchar>

using Microsoft::WRL::ComPtr;

ComPtr<IMMDevice> findBoardEndpoint(EDataFlow flow)
{
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDeviceCollection> devices;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))
        || FAILED(enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &devices)))
        return {};
    UINT count = 0;
    devices->GetCount(&count);
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> device;
        ComPtr<IPropertyStore> store;
        if (FAILED(devices->Item(i, &device)) || FAILED(device->OpenPropertyStore(STGM_READ, &store))) continue;
        PROPVARIANT name;
        PropVariantInit(&name);
        const bool match = SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &name)) && name.vt == VT_LPWSTR
                           && std::wcsstr(name.pwszVal, L"STM32F4 Audio Streamer");
        PropVariantClear(&name);
        if (match) return device;
    }
    return {};
}
