#include "hidlink.h"

#include <cerrno>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <linux/hidraw.h>
#include <string>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {
// For example /dev/hidraw3, or empty
std::string findBoard()
{
    std::error_code error;
    for (const auto &entry : std::filesystem::directory_iterator("/sys/class/hidraw", error)) {
        std::ifstream info(entry.path() / "device/uevent");
        for (std::string line; std::getline(info, line);)
            if (line == "HID_ID=0003:00000483:00005730") return "/dev/" + entry.path().filename().string();
    }
    return {};
}
} // namespace

HidLink::Result HidLink::open()
{
    close();
    const std::string path = findBoard();
    if (path.empty()) return NotFound;
    m_handle = ::open(path.c_str(), O_RDWR | O_CLOEXEC);
    if (isOpen()) return Opened;
    return errno == EACCES || errno == EPERM ? NoAccess : NotFound;
}

void HidLink::close()
{
    if (isOpen()) ::close(static_cast<int>(m_handle));
    m_handle = -1;
}

std::optional<HidLink::Report> HidLink::read(unsigned char number)
{
    Report r{};
    r[0] = number;
    if (ioctl(static_cast<int>(m_handle), HIDIOCGFEATURE(ReportBytes), r.data()) < 0) return std::nullopt;
    return r;
}

bool HidLink::write(Report r) { return ioctl(static_cast<int>(m_handle), HIDIOCSFEATURE(ReportBytes), r.data()) >= 0; }
