"""Reads and changes the settings of the STM32F4 Audio Streamer over USB. Windows only.

  python control.py                         show settings and status
  python control.py mode=beam angle=30      change settings
  python control.py --watch                 show the status until Ctrl+C

  mode     mic1, mic2, beam, directional
  angle    beam direction, -90 to 90 degrees: 0 = straight ahead, 90 = side of mic 1
  front    directional: the mic that points at the speaker, 1 or 2
  trim     correction for mic 2, -6.0 to 6.0 dB
  gain     0 to 40 dB
  noise    noise reduction, 0 (off) to 30 dB
  voice    normal, deep, high, robot, radio, cave or anonymous
  sounds   level of the soundboard, 0 to 100 %
  eq       equaliser, 0 or 1; its bands are eq63 eq125 eq250 eq500 eq1k eq2k eq4k eq8k eq16k,
           each -12 to 12 dB
  play     starts a sound, by its number from 0; -1 stops
  mute     0 or 1
  monitor  0 to 100 %: hear the microphone on the sound output (loudspeakers can howl!)
  test     off, tone (beeps on the sound output), and for the test programs: counter,
           loop_left, loop_right

Changed settings are kept after unplugging, except mute, monitor and test.
"""
import ctypes as C
import struct
import sys
import time
from ctypes import wintypes as W

NAMES = ["mode", "angle", "front", "trim", "gain", "mute", "monitor", "test", "noise", "voice", "sounds", "eq",
         "eq63", "eq125", "eq250", "eq500", "eq1k", "eq2k", "eq4k", "eq8k", "eq16k"]
CHOICES = {"mode": ["mic1", "mic2", "beam", "directional"], "test": ["off", "counter", "tone", "loop_left", "loop_right"], "front": ["1", "2"],
           "voice": ["normal", "anonymous", "deep", "high", "robot", "radio", "cave"]}
SCALE = {"trim": 10}
DEVICE = "vid_0483&pid_5730"
STATUS = "<BBhhhhHHHIIIBBhhhHIbB"
STATUS_NAMES = ["report", "streaming", "mic1", "mic2", "out", "limiter", "dsp", "dsp_peak", "cpu",
                "late_blocks", "usb_resyncs", "usb_missed", "playing", "muted", "volume",
                "play_left", "play_right", "play_waiting", "play_dropouts", "sound", "sound_percent"]

kernel32 = C.WinDLL("kernel32", use_last_error=True)
setupapi = C.WinDLL("setupapi", use_last_error=True)
hid = C.WinDLL("hid", use_last_error=True)


class InterfaceData(C.Structure):
    _fields_ = [("size", W.DWORD), ("guid", C.c_ubyte * 16), ("flags", W.DWORD), ("reserved", C.c_void_p)]


kernel32.CreateFileW.restype = W.HANDLE
kernel32.CreateFileW.argtypes = [W.LPCWSTR, W.DWORD, W.DWORD, C.c_void_p, W.DWORD, W.DWORD, W.HANDLE]
kernel32.CloseHandle.argtypes = [W.HANDLE]
setupapi.SetupDiGetClassDevsW.restype = W.HANDLE
setupapi.SetupDiGetClassDevsW.argtypes = [C.c_void_p, W.LPCWSTR, W.HWND, W.DWORD]
setupapi.SetupDiEnumDeviceInterfaces.argtypes = [W.HANDLE, C.c_void_p, C.c_void_p, W.DWORD, C.c_void_p]
setupapi.SetupDiGetDeviceInterfaceDetailW.argtypes = [W.HANDLE, C.c_void_p, C.c_void_p, W.DWORD, C.c_void_p, C.c_void_p]
setupapi.SetupDiDestroyDeviceInfoList.argtypes = [W.HANDLE]
hid.HidD_SetFeature.argtypes = hid.HidD_GetFeature.argtypes = [W.HANDLE, C.c_void_p, W.ULONG]
hid.HidD_SetFeature.restype = hid.HidD_GetFeature.restype = C.c_ubyte
INVALID = W.HANDLE(-1).value


def find_path():
    guid = (C.c_ubyte * 16)()
    hid.HidD_GetHidGuid(guid)
    devices = setupapi.SetupDiGetClassDevsW(guid, None, None, 0x12)  # present, interfaces
    try:
        i = 0
        data = InterfaceData(size=C.sizeof(InterfaceData))
        while setupapi.SetupDiEnumDeviceInterfaces(devices, None, guid, i, C.byref(data)):
            buf = C.create_string_buffer(2048)
            C.memmove(buf, struct.pack("<I", 8), 4)  # size of the fixed part on 64-bit Windows
            if setupapi.SetupDiGetDeviceInterfaceDetailW(devices, C.byref(data), buf, len(buf), None, None):
                path = C.wstring_at(C.addressof(buf) + 4)
                if DEVICE in path.lower():
                    return path
            i += 1
    finally:
        setupapi.SetupDiDestroyDeviceInfoList(devices)
    raise SystemExit("STM32F4 Audio Streamer not found: is USB-C connected?")


class Board:
    def __init__(self):
        self.handle = kernel32.CreateFileW(find_path(), 0xC0000000, 3, None, 3, 0, None)
        if self.handle == INVALID:
            raise OSError(C.get_last_error(), "Cannot open the control channel")

    def __enter__(self):
        return self

    def __exit__(self, *_):
        kernel32.CloseHandle(self.handle)

    def _get(self, report):
        buf = C.create_string_buffer(bytes([report]) + bytes(63), 64)
        if not hid.HidD_GetFeature(self.handle, buf, 64):
            raise OSError(C.get_last_error(), "Reading from the board failed")
        return buf.raw

    def set_raw(self, number, value):
        buf = C.create_string_buffer(struct.pack("<BBh", 1, number, value) + bytes(60), 64)
        if not hid.HidD_SetFeature(self.handle, buf, 64):
            raise OSError(C.get_last_error(), "Writing to the board failed")

    def set(self, name, value):
        if name in CHOICES:
            raw = CHOICES[name].index(str(value))
        else:
            raw = round(float(value) * SCALE.get(name, 1))
        self.set_raw(NAMES.index(name), raw)

    def settings(self):
        raw = self._get(2)
        if raw[1] != 1:
            raise SystemExit(f"Unknown protocol version {raw[1]}: update control.py")
        values = struct.unpack_from(f"<{raw[2]}h", raw, 3)
        out = {}
        for name, v in zip(NAMES, values):
            out[name] = CHOICES[name][v] if name in CHOICES else v / SCALE[name] if name in SCALE else v
        return out

    def status(self):
        s = dict(zip(STATUS_NAMES, struct.unpack_from(STATUS, self._get(3))))
        for k in ("mic1", "mic2", "out", "limiter", "volume", "play_left", "play_right"):
            s[k] /= 100
        for k in ("dsp", "dsp_peak", "cpu"):
            s[k] /= 10
        return s


def line(s):
    return (f"mic 1 {s['mic1']:6.1f}  mic 2 {s['mic2']:6.1f}  out {s['out']:6.1f} dBFS  limiter {s['limiter']:5.1f} dB  "
            f"sound {s['dsp']:4.1f} % (peak {s['dsp_peak']:4.1f})  processor {s['cpu']:4.1f} %  "
            f"late {s['late_blocks']}  {'recording' if s['streaming'] else 'idle'}  |  PC sound "
            + (f"{s['play_left']:.0f} {s['play_right']:.0f} dBFS" if s["playing"] else "off")
            + f", volume {'muted' if s['muted'] else str(s['volume']) + ' dB'}, dropouts {s['play_dropouts']}")


if __name__ == "__main__":
    args = sys.argv[1:]
    if "-h" in args or "--help" in args:
        raise SystemExit(__doc__)
    with Board() as board:
        for a in args:
            if a == "--watch":
                continue
            name, _, value = a.partition("=")
            try:
                board.set(name, value)
            except ValueError:
                raise SystemExit(f"'{a}' is not a valid setting. See: python control.py --help")
        print("  ".join(f"{k}={v}" for k, v in board.settings().items()))
        try:
            while True:
                time.sleep(0.1)
                print(line(board.status()), end="\r" if "--watch" in args else "\n", flush=True)
                if "--watch" not in args:
                    break
        except KeyboardInterrupt:
            print()
