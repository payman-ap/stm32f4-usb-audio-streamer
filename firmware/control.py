"""Reads and changes the settings of the STM32F4 Audio Streamer over USB. Windows only.

  python control.py                         show settings and status
  python control.py mode=beam angle=30      change settings
  python control.py --presets               show the presets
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
  preset   switches to a preset, by its name or number from 0
  save     saves the settings as an own preset with this name, or replaces that one
  delete   deletes an own preset, by its name or number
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
PLAY, USE, SAVE, PRESETS, NAME_BYTES, KEEP = 255, 254, 253, 10, 28, -128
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

    def preset(self, i):
        """name ("" = free place), ready (part of the firmware) and values (without those that stay as they are)"""
        raw = self._get(5 + i)
        values = struct.unpack_from(f"<{raw[2]}b", raw, 3)
        return {"name": raw[31:31 + NAME_BYTES].split(b"\0")[0].decode("utf-8", "ignore"), "ready": bool(raw[1]),
                "values": {n: v for n, v in zip(NAMES, values) if v != KEEP}}

    def presets(self):
        return [self.preset(i) for i in range(PRESETS)]

    def find_preset(self, which):
        names = [p["name"] for p in self.presets()]
        if which in names:
            return names.index(which)
        if which.isdigit() and int(which) < PRESETS and names[int(which)]:
            return int(which)
        raise ValueError(which)

    def use_preset(self, i):
        self.set_raw(USE, i)

    def save_preset(self, i, name):
        """An empty name deletes."""
        text = name.encode()[:NAME_BYTES - 1].decode("utf-8", "ignore").encode()
        buf = C.create_string_buffer(struct.pack("<BBh", 1, SAVE, i) + text.ljust(60, b"\0"), 64)
        if not hid.HidD_SetFeature(self.handle, buf, 64):
            raise OSError(C.get_last_error(), "Writing to the board failed")

    def save_as(self, name):
        presets = self.presets()
        same = [i for i, p in enumerate(presets) if p["name"] == name]
        free = [i for i, p in enumerate(presets) if not p["name"]]
        if not name or (same and presets[same[0]]["ready"]):
            raise SystemExit(f"'{name}' cannot be used as a name")
        if not same and not free:
            raise SystemExit("No free place: delete a preset first")
        self.save_preset((same or free)[0], name)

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
            if a == "--presets":
                for i, p in enumerate(board.presets()):
                    print(f"{i}  {p['name'] or '(free)'}", *[f"{k}={v}" for k, v in p["values"].items() if p["name"]])
                continue
            name, _, value = a.partition("=")
            try:
                if name == "play":
                    board.set_raw(PLAY, int(value))
                elif name == "preset":
                    board.use_preset(board.find_preset(value))
                elif name == "save":
                    board.save_as(value)
                elif name == "delete":
                    i = board.find_preset(value)
                    if board.preset(i)["ready"]:
                        raise SystemExit("Ready-made presets cannot be deleted")
                    board.save_preset(i, "")
                else:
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
