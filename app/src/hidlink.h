// The board's USB control channel: HID feature reports of 64 bytes, see
// firmware/src/usb_control.h. Implemented for each system in hidlink_*.cpp.
#pragma once
#include <array>
#include <cstdint>
#include <optional>

class HidLink
{
public:
    static constexpr int ReportBytes = 64;
    using Report = std::array<unsigned char, ReportBytes>; // the first byte is the report number
    enum Result { Opened, NotFound, NoAccess };

    HidLink() = default;
    HidLink(const HidLink &) = delete;
    HidLink &operator=(const HidLink &) = delete;
    ~HidLink() { close(); }

    Result open();
    void close();
    bool isOpen() const { return m_handle != -1; }
    std::optional<Report> read(unsigned char number);
    bool write(Report r);

private:
    std::intptr_t m_handle = -1;
};
