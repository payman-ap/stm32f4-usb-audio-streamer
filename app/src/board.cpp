#include "board.h"

#include <windows.h>
#include <hidsdi.h>
#include <setupapi.h>

#include <chrono>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

namespace {
constexpr int ReportBytes = 64;
constexpr int ProtocolVersion = 1;
constexpr int PlayCommand = 255; // instead of a setting
constexpr int MatchReadings = 60; // 3 s
using Report = std::array<unsigned char, ReportBytes>;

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

class Link
{
public:
    ~Link() { close(); }
    bool isOpen() const { return m_handle != INVALID_HANDLE_VALUE; }
    bool open()
    {
        const std::wstring path = findBoard();
        if (path.empty()) return false;
        m_handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, 0, nullptr);
        return isOpen();
    }
    void close()
    {
        if (isOpen()) CloseHandle(m_handle);
        m_handle = INVALID_HANDLE_VALUE;
    }
    std::optional<Report> read(unsigned char number)
    {
        Report r{};
        r[0] = number;
        if (!HidD_GetFeature(m_handle, r.data(), ReportBytes)) return std::nullopt;
        return r;
    }
    bool write(int setting, int value)
    {
        Report r{};
        r[0] = 1;
        r[1] = static_cast<unsigned char>(setting);
        r[2] = static_cast<unsigned char>(value);
        r[3] = static_cast<unsigned char>(value >> 8);
        return HidD_SetFeature(m_handle, r.data(), ReportBytes);
    }

private:
    HANDLE m_handle = INVALID_HANDLE_VALUE;
};

template<typename T> T get(const Report &r, int offset)
{
    T v;
    std::memcpy(&v, r.data() + offset, sizeof(v));
    return v;
}
} // namespace

Board::Board(QObject *parent) : QObject(parent)
{
    m_thread = std::thread([this] { run(); });
}

Board::~Board()
{
    m_stop = true;
    m_thread.join();
}

void Board::set(Setting id, int value)
{
    if (m_settings[id] == value) return;
    m_settings[id] = value;
    {
        std::lock_guard lock(m_mutex);
        m_toWrite[id] = value; // only the newest value counts while a slider moves
        ++m_writes;
    }
    emit settingsChanged();
}

void Board::setEqBand(int band, int gainDb)
{
    if (band >= 0 && band < int(EQ_BANDS)) set(static_cast<Setting>(Eq + band), gainDb);
}

void Board::playSound(int number)
{
    std::lock_guard lock(m_mutex);
    m_toWrite[PlayCommand] = number;
}

void Board::run()
{
    using namespace std::chrono;
    Link link;
    int turn = 0;
    const auto setConnected = [this](bool on) {
        QMetaObject::invokeMethod(this, [this, on] {
            if (m_connected == on) return;
            m_connected = on;
            if (!on) applyStatus({});
            emit connectedChanged();
        });
    };

    while (!m_stop) {
        if (!link.isOpen()) {
            {
                std::lock_guard lock(m_mutex);
                m_toWrite.clear(); // changes made while disconnected are not applied later
            }
            if (!link.open()) {
                for (int i = 0; i < 10 && !m_stop; ++i) std::this_thread::sleep_for(50ms);
                continue;
            }
            turn = 0;
        }

        std::map<int, int> writes;
        unsigned writesSeen;
        {
            std::lock_guard lock(m_mutex);
            writes.swap(m_toWrite);
            writesSeen = m_writes;
        }
        bool ok = true;
        for (const auto &[id, value] : writes) ok = ok && link.write(id, value);

        if (ok && turn % 10 == 0) { // other programs may change settings too
            const auto r = link.read(2);
            ok = r && (*r)[1] == ProtocolVersion;
            if (ok) {
                Values values{};
                for (int i = 0; i < SettingCount && i < (*r)[2]; ++i) values[i] = get<qint16>(*r, 3 + 2 * i);
                QMetaObject::invokeMethod(this, [=, this] { applySettings(values, writesSeen); });
                if (turn == 0) {
                    QStringList sounds;
                    if (const auto names = link.read(4)) { // older firmware does not have it
                        const char *p = reinterpret_cast<const char *>(names->data()) + 2;
                        const char *end = reinterpret_cast<const char *>(names->data()) + ReportBytes;
                        for (int i = 0; i < (*names)[1] && p < end; ++i) {
                            const qsizetype length = qstrnlen(p, end - p);
                            sounds << QString::fromUtf8(p, length);
                            p += length + 1;
                        }
                    }
                    QMetaObject::invokeMethod(this, [this, sounds] {
                        if (sounds == m_sounds) return;
                        m_sounds = sounds;
                        emit soundsChanged();
                    });
                    setConnected(true);
                }
            }
        }
        if (ok) {
            const auto r = link.read(3);
            ok = r.has_value();
            if (ok) {
                Status s;
                s.mic1 = get<qint16>(*r, 2) / 100.0;
                s.mic2 = get<qint16>(*r, 4) / 100.0;
                s.out = get<qint16>(*r, 6) / 100.0;
                s.limiter = get<qint16>(*r, 8) / 100.0;
                s.dsp = get<quint16>(*r, 10) / 10.0;
                s.cpu = get<quint16>(*r, 14) / 10.0;
                s.problems = static_cast<int>(get<quint32>(*r, 16) + get<quint32>(*r, 20) + get<quint32>(*r, 38));
                s.playing = (*r)[28] != 0;
                s.speakerMuted = (*r)[29] != 0;
                s.speakerVolume = get<qint16>(*r, 30) / 100.0;
                s.playLeft = get<qint16>(*r, 32) / 100.0;
                s.playRight = get<qint16>(*r, 34) / 100.0;
                s.sound = get<qint8>(*r, 42);
                s.soundProgress = (*r)[43] / 100.0;
                QMetaObject::invokeMethod(this, [=, this] { applyStatus(s); });
            }
        }
        if (!ok) {
            link.close();
            setConnected(false);
            std::this_thread::sleep_for(500ms);
            continue;
        }
        ++turn;
        std::this_thread::sleep_for(50ms);
    }
}

void Board::applySettings(const Values &values, unsigned writesSeen)
{
    {
        std::lock_guard lock(m_mutex);
        if (writesSeen != m_writes) return; // changed here in the meantime
    }
    if (values == m_settings) return;
    m_settings = values;
    emit settingsChanged();
}

void Board::applyStatus(const Status &status)
{
    m_status = status;
    emit statusChanged();

    if (m_matchProgress < 0) return;
    if (!m_connected) {
        m_matchProgress = -1;
    } else {
        // The board has already applied the current correction to mic 2
        m_matchSum += status.mic1 - status.mic2;
        m_matchProgress = double(++m_matchCount) / MatchReadings;
        if (m_matchCount == MatchReadings) {
            m_matchProgress = -1;
            setTrim(qBound(-60, trim() + qRound(10 * m_matchSum / MatchReadings), 60));
            emit matchFinished(trim() / 10.0);
        }
    }
    emit matchProgressChanged();
}

void Board::matchMicrophones()
{
    if (!m_connected || m_matchProgress >= 0) return;
    m_matchCount = 0;
    m_matchSum = 0;
    m_matchProgress = 0;
    emit matchProgressChanged();
}
