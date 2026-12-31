"""Records from the board through Windows and reports what arrives.

  python test_mic.py [seconds]            sound level, saves recording.wav
  python test_mic.py [seconds] --counter  checks for lost frames: the board sends a frame
                                          counter instead of sound during the test
"""
import ctypes as C
import sys
import time
import uuid
import wave
from pathlib import Path

import numpy as np

from control import Board

FS = 48000
CHANNELS = 1
BYTES_PER_FRAME = CHANNELS * 3
NAME = "STM32F4 Audio Streamer"

# Windows audio (WASAPI) in exclusive mode: the samples arrive exactly as the board sent
# them. The normal shared mode passes them through Windows' audio enhancements first.
ole32 = C.OleDLL("ole32")


def guid(text):
    return (C.c_ubyte * 16).from_buffer_copy(uuid.UUID(text).bytes_le)


class Format(C.Structure):  # WAVEFORMATEXTENSIBLE
    _pack_ = 1
    _fields_ = [("tag", C.c_uint16), ("channels", C.c_uint16), ("fs", C.c_uint32), ("bytes_per_s", C.c_uint32),
                ("block", C.c_uint16), ("bits", C.c_uint16), ("extra", C.c_uint16),
                ("valid_bits", C.c_uint16), ("channel_mask", C.c_uint32), ("sub_format", C.c_ubyte * 16)]


class PropertyKey(C.Structure):
    _fields_ = [("fmtid", C.c_ubyte * 16), ("pid", C.c_uint32)]


class PropVariant(C.Structure):
    _fields_ = [("type", C.c_uint16), ("reserved", C.c_uint16 * 3), ("text", C.c_wchar_p), ("more", C.c_void_p)]


def call(obj, index, *args):
    """Calls method number `index` of a COM object; raises OSError on failure."""
    vtable = C.cast(obj, C.POINTER(C.POINTER(C.c_void_p)))[0]
    types = [type(a) if isinstance(a, C._SimpleCData) else C.c_void_p for a in args]
    return C.WINFUNCTYPE(C.HRESULT, C.c_void_p, *types)(vtable[index])(obj, *args)


def release(*objects):
    """An exclusive stream blocks the device until all its objects are released."""
    for obj in objects:
        if obj:
            C.WINFUNCTYPE(C.c_ulong, C.c_void_p)(C.cast(obj, C.POINTER(C.POINTER(C.c_void_p)))[0][2])(obj)


def find_device(playback=False, default=False):
    """Returns (device, name) of the board, or of the Windows default device."""
    ole32.CoInitializeEx(None, 0)
    enum, devices, count = C.c_void_p(), C.c_void_p(), C.c_uint32()
    ole32.CoCreateInstance(guid("BCDE0395-E52F-467C-8E3D-C4579291692E"), None, 23,
                           guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), C.byref(enum))
    flow = C.c_uint32(0 if playback else 1)
    if default:
        dev = C.c_void_p()
        call(enum, 4, flow, C.c_uint32(0), C.byref(dev))
    else:
        call(enum, 3, flow, C.c_uint32(1), C.byref(devices))  # active devices
        call(devices, 3, C.byref(count))
    key = PropertyKey(guid("A45C254E-DF1C-4EFD-8020-67D146A850E0"), 14)  # friendly name
    names = []
    for i in range(1 if default else count.value):
        store, value = C.c_void_p(), PropVariant()
        if not default:
            dev = C.c_void_p()
            call(devices, 4, C.c_uint32(i), C.byref(dev))
        call(dev, 4, C.c_uint32(0), C.byref(store))
        call(store, 5, C.byref(key), C.byref(value))
        names.append(value.text)
        if default or NAME in (value.text or ""):
            return dev, value.text
    raise SystemExit(f"'{NAME}' not found among the devices: {names}")


def record(seconds):
    """Returns the raw 24-bit samples as int32."""
    dev, name = find_device()
    print("Recording from:", name)
    client, capture = C.c_void_p(), C.c_void_p()
    call(dev, 3, guid("1CB9AD4C-DBFA-4C32-B178-C2F568A703B2"), C.c_uint32(23), None, C.byref(client))
    fmt = Format(0xFFFE, CHANNELS, FS, FS * BYTES_PER_FRAME, BYTES_PER_FRAME, 24, 22, 24, 4,
                 guid("00000001-0000-0010-8000-00AA00389B71"))
    exclusive, buffer_100ns = 1, 1_000_000  # 100 ms
    call(client, 3, C.c_uint32(exclusive), C.c_uint32(0), C.c_int64(buffer_100ns), C.c_int64(0), C.byref(fmt), None)
    call(client, 14, guid("C8ADBD64-E71E-48A0-A4DE-185C395CD317"), C.byref(capture))

    blocks, frames_total, gaps = [], 0, 0
    frames_wanted = int(seconds * FS)
    deadline = time.monotonic() + seconds + 3
    call(client, 10)
    try:
        while frames_total < frames_wanted and time.monotonic() < deadline:
            frames = C.c_uint32()
            call(capture, 5, C.byref(frames))
            if not frames.value:
                time.sleep(0.002)
                continue
            data, flags = C.c_void_p(), C.c_uint32()
            call(capture, 3, C.byref(data), C.byref(frames), C.byref(flags), None, None)
            blocks.append(C.string_at(data, frames.value * BYTES_PER_FRAME))
            gaps += bool(flags.value & 1) and frames_total > 0
            frames_total += frames.value
            call(capture, 4, frames)
    finally:
        call(client, 11)
        release(capture, client, dev)
    if frames_total < frames_wanted:
        print(f"WARNING: only {frames_total} of {frames_wanted} frames arrived")
    if gaps:
        print(f"WARNING: Windows reported {gaps} gaps")
    b = np.frombuffer(b"".join(blocks), np.uint8).reshape(-1, 3).astype(np.int32)
    return ((b[..., 0] << 8 | b[..., 1] << 16 | b[..., 2] << 24) >> 8)


def db(x):
    return 20 * np.log10(max(float(x), 1e-9))


def report_level(x):
    x = x[FS // 2:] / 2**23  # skip the start; full scale = 1.0
    print(f"level {db(np.sqrt(np.mean(x**2))):6.1f} dBFS  peak {db(np.abs(x).max()):6.1f} dBFS  offset {x.mean():+.5f}")


def check_counter(x):
    x = x[FS // 10:].astype(np.int64)  # skip the start
    steps = np.diff(x)
    bad = np.flatnonzero((steps != 1) & (steps != -0x3FFFFF))
    ok = len(bad) == 0 and len(x) > 0
    print(f"{'PASS' if ok else 'FAIL'}: {len(x)} frames checked, {len(bad)} jumps")
    if len(bad):
        print("steps at the first jumps:", steps[bad[:10]])
    return ok


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    seconds = float(args[0]) if args else 5
    if "--counter" in sys.argv:
        with Board() as board:
            board.set("test", "counter")
            try:
                x = record(seconds)
            finally:
                board.set("test", "off")
        sys.exit(not check_counter(x))
    x = record(seconds)
    report_level(x)
    path = Path(__file__).with_name("recording.wav")
    with wave.open(str(path), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(3)
        f.setframerate(FS)
        f.writeframes(x.astype("<i4").reshape(-1, 1).view(np.uint8)[:, :3].tobytes())
    print("Saved", path)
