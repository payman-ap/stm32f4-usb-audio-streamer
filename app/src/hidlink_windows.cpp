#include "hidlink.h"

#include <windows.h>
#include <hidsdi.h>
#include <setupapi.h>

#include <string>
#include <vector>

namespace {
std::wstring findBoard()
{
    GUID guid;
    HidD_GetHidGuid(&guid);
    HDEVINFO devices = SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE) return {};
    std::wstring found;
    SP_DEVICE_INTERFACE_DATA data{};
    data.cbSize = sizeof(data);
    for (DWORD i = 0; found.empty() && SetupDiEnumDeviceInterfaces(devices, nullptr, &guid, i, &data); ++i) {
        DWORD bytes = 0;
        SetupDiGetDeviceInterfaceDetailW(devices, &data, nullptr, 0, &bytes, nullptr);
        if (bytes < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)) continue;
        std::vector<unsigned char> buffer(bytes);
        auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(buffer.data());
        detail->cbSize = sizeof(*detail);
        if (!SetupDiGetDeviceInterfaceDetailW(devices, &data, detail, bytes, nullptr, nullptr)) continue;
        std::wstring path = detail->DevicePath;
        for (wchar_t &c : path) c = static_cast<wchar_t>(towlower(c));
        if (path.find(L"vid_0483&pid_5730") != std::wstring::npos) found = path;
    }
    SetupDiDestroyDeviceInfoList(devices);
    return found;
}

HANDLE handle(std::intptr_t h) { return reinterpret_cast<HANDLE>(h); }
} // namespace

HidLink::Result HidLink::open()
{
    close();
    const std::wstring path = findBoard();
    if (path.empty()) return NotFound;
    m_handle = reinterpret_cast<std::intptr_t>(CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                                           nullptr, OPEN_EXISTING, 0, nullptr)); // -1 if it fails
    if (isOpen()) return Opened;
    return GetLastError() == ERROR_ACCESS_DENIED ? NoAccess : NotFound;
}

void HidLink::close()
{
    if (isOpen()) CloseHandle(handle(m_handle));
    m_handle = -1;
}

std::optional<HidLink::Report> HidLink::read(unsigned char number)
{
    Report r{};
    r[0] = number;
    if (!HidD_GetFeature(handle(m_handle), r.data(), ReportBytes)) return std::nullopt;
    return r;
}

bool HidLink::write(Report r) { return HidD_SetFeature(handle(m_handle), r.data(), ReportBytes); }
