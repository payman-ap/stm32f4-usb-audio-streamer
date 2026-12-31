"""Records from the board through Windows and reports what arrives.

  python test_mic.py [seconds]            sound level of each mic, saves recording.wav
  python test_mic.py [seconds] --counter  checks for lost frames; needs mic_test_signal = 1
                                          in the firmware (set it with the debugger)
"""
import ctypes as C
import sys
import time
import uuid
import wave
from pathlib import Path

import numpy as np

FS = 48000
CHANNELS = 2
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


def find_device():
    ole32.CoInitializeEx(None, 0)
    enum, devices, count = C.c_void_p(), C.c_void_p(), C.c_uint32()
    ole32.CoCreateInstance(guid("BCDE0395-E52F-467C-8E3D-C4579291692E"), None, 23,
                           guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), C.byref(enum))
    call(enum, 3, C.c_uint32(1), C.c_uint32(1), C.byref(devices))  # active recording devices
    call(devices, 3, C.byref(count))
    key = PropertyKey(guid("A45C254E-DF1C-4EFD-8020-67D146A850E0"), 14)  # friendly name
    names = []
    for i in range(count.value):
        dev, store, value = C.c_void_p(), C.c_void_p(), PropVariant()
        call(devices, 4, C.c_uint32(i), C.byref(dev))
        call(dev, 4, C.c_uint32(0), C.byref(store))
        call(store, 5, C.byref(key), C.byref(value))
        names.append(value.text)
        if NAME in (value.text or ""):
            return dev, value.text
    raise SystemExit(f"'{NAME}' not found among recording devices: {names}")


def record(seconds):
    """Returns the raw 24-bit samples as int32, shape (frames, channels)."""
    dev, name = find_device()
    print("Recording from:", name)
    client, capture = C.c_void_p(), C.c_void_p()
    call(dev, 3, guid("1CB9AD4C-DBFA-4C32-B178-C2F568A703B2"), C.c_uint32(23), None, C.byref(client))
    fmt = Format(0xFFFE, CHANNELS, FS, FS * BYTES_PER_FRAME, BYTES_PER_FRAME, 24, 22, 24, 3,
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
    if frames_total < frames_wanted:
        print(f"WARNING: only {frames_total} of {frames_wanted} frames arrived")
    if gaps:
        print(f"WARNING: Windows reported {gaps} gaps")
    b = np.frombuffer(b"".join(blocks), np.uint8).reshape(-1, CHANNELS, 3).astype(np.int32)
    return ((b[..., 0] << 8 | b[..., 1] << 16 | b[..., 2] << 24) >> 8)


def db(x):
    return 20 * np.log10(max(float(x), 1e-9))


def report_levels(x):
    x = x[FS // 2:] / 2**23  # skip the start; full scale = 1.0
    for ch, name in enumerate(("left ", "right")):
        s = x[:, ch].astype(np.float64)
        ac = s - s.mean()
        print(f"{name}: level {db(np.sqrt(np.mean(ac**2))):6.1f} dBFS  peak {db(np.abs(ac).max()):6.1f} dBFS"
              f"  offset {s.mean():+.5f}  different values {len(np.unique(s))}")
    a, b = x[:, 0] - x[:, 0].mean(), x[:, 1] - x[:, 1].mean()
    energy = float(np.sqrt((a.astype(float)**2).sum() * (b.astype(float)**2).sum()))
    if energy:
        n = 1 << 18
        cc = np.fft.irfft(np.fft.rfft(a[:n // 2], n) * np.conj(np.fft.rfft(b[:n // 2], n)))
        lags = np.r_[cc[-48:], cc[:49]]
        k = int(np.argmax(np.abs(lags)))
        norm = float(np.linalg.norm(a[:n // 2].astype(float)) * np.linalg.norm(b[:n // 2].astype(float)))
        print(f"left/right similarity: {lags[k] / norm:+.2f} at {k - 48:+d} samples")


def check_counter(x):
    v = x.astype(np.int64)
    start = np.flatnonzero(v[:, 0])
    if not len(start):
        raise SystemExit("FAIL: only silence arrived")
    v = v[start[0] + FS // 10:]  # skip the start
    steps = np.diff(v[:, 0])
    bad = np.count_nonzero((steps != 1) & (steps != -0x3FFFFF))
    swapped = np.count_nonzero(v[:, 1] != -v[:, 0])
    print(f"{'PASS' if not bad and not swapped else 'FAIL'}: {len(v)} frames checked, "
          f"{bad} jumps, {swapped} frames with a wrong right channel")
    if bad:
        print("steps at the first jumps:", steps[(steps != 1)][:10])


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    x = record(float(args[0]) if args else 5)
    if "--counter" in sys.argv:
        check_counter(x)
    else:
        report_levels(x)
        path = Path(__file__).with_name("recording.wav")
        with wave.open(str(path), "wb") as f:
            f.setnchannels(CHANNELS)
            f.setsampwidth(3)
            f.setframerate(FS)
            f.writeframes(x.astype("<i4").reshape(-1, 1).view(np.uint8)[:, :3].tobytes())
        print("Saved", path)
