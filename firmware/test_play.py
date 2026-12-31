"""Checks the sound from the PC to the board: plays random samples, records them back through
the microphone channel and compares every sample. The sound output of the board is silent
during the test, and the volume is restored afterwards.

  python test_play.py [seconds]    default 40, half for each side
"""
import ctypes as C
import sys
import threading
import time

import numpy as np

import test_mic as tm
from control import Board

FS = 48000


class EndpointVolume:
    """The Windows volume control of the board's speaker."""

    def __init__(self):
        dev, self.name = tm.find_device(playback=True)
        self.obj = C.c_void_p()
        tm.call(dev, 3, tm.guid("5CDF2C82-841E-4546-9722-0CF74078229A"), C.c_uint32(23), None, C.byref(self.obj))

    def get_db(self):
        v = C.c_float()
        tm.call(self.obj, 8, C.byref(v))
        return v.value

    def set_db(self, v):
        tm.call(self.obj, 6, C.c_float(v), None)

    def get_mute(self):
        v = C.c_int()
        tm.call(self.obj, 15, C.byref(v))
        return bool(v.value)

    def set_mute(self, on):
        tm.call(self.obj, 14, C.c_int(on), None)

    def range_db(self):
        v = [C.c_float() for _ in range(3)]
        tm.call(self.obj, 20, *[C.byref(x) for x in v])
        return [x.value for x in v]


def play(samples, stop, errors):
    """Plays int32 samples (24-bit values, shape (frames, 2)) in exclusive mode until done or stopped."""
    client, render, size = C.c_void_p(), C.c_void_p(), C.c_uint32()
    try:
        dev, _ = tm.find_device(playback=True)
        tm.call(dev, 3, tm.guid("1CB9AD4C-DBFA-4C32-B178-C2F568A703B2"), C.c_uint32(23), None, C.byref(client))
        fmt = tm.Format(0xFFFE, 2, FS, FS * 6, 6, 24, 22, 24, 3, tm.guid("00000001-0000-0010-8000-00AA00389B71"))
        tm.call(client, 3, C.c_uint32(1), C.c_uint32(0), C.c_int64(1_000_000), C.c_int64(0), C.byref(fmt), None)
        tm.call(client, 4, C.byref(size))
        tm.call(client, 14, tm.guid("F294ACFC-3146-4483-A7BF-ADDCA7C260E2"), C.byref(render))
        data = samples.astype("<i4").reshape(-1, 1).view(np.uint8)[:, :3].tobytes()
        pos, started = 0, False
        while pos < len(data) and not stop.is_set():
            padding = C.c_uint32()
            tm.call(client, 6, C.byref(padding))
            n = min(size.value - padding.value, (len(data) - pos) // 6)
            if n:
                buf = C.c_void_p()
                tm.call(render, 3, C.c_uint32(n), C.byref(buf))
                C.memmove(buf, data[pos:pos + 6 * n], 6 * n)
                tm.call(render, 4, C.c_uint32(n), C.c_uint32(0))
                pos += 6 * n
            if not started:
                tm.call(client, 10)
                started = True
            time.sleep(0.005)
        tm.call(client, 11)
    except Exception as e:
        errors.append(e)
    finally:
        tm.release(render, client)


def loop(board, side, seconds, samples):
    """Returns (what was played on this side, what came back)."""
    board.set("test", ["loop_left", "loop_right"][side])
    stop, errors = threading.Event(), []
    t = threading.Thread(target=play, args=(samples, stop, errors))
    t.start()
    try:
        time.sleep(0.5)
        back = tm.record(seconds)
        status = board.status()
    finally:
        stop.set()
        t.join()
        board.set("test", "off")
    if errors:
        raise errors[0]
    return samples[:, side], back, status


def align(sent, back):
    """Index in `sent` of the first recorded sample."""
    x = back[2000:2000 + 4096].astype(float)
    n = 4 * FS
    y = sent[:n].astype(float)
    size = 1 << 19
    c = np.fft.irfft(np.fft.rfft(y, size) * np.conj(np.fft.rfft(x, size)), size)
    return int(np.argmax(np.abs(c[:n]))) - 2000


if __name__ == "__main__":
    seconds = float(sys.argv[1]) if len(sys.argv) > 1 else 40
    rng = np.random.default_rng(1)
    ok = True
    volume = EndpointVolume()
    before = volume.get_db(), volume.get_mute()
    print(f"Windows volume of {volume.name}: {before[0]:.1f} dB, muted: {before[1]}, range {volume.range_db()}")
    with Board() as board:
        at_start = board.status()
        try:
            volume.set_mute(False)
            volume.set_db(0)
            samples = rng.integers(-2**23, 2**23, (int((seconds / 2 + 3) * FS), 2), dtype=np.int32)
            for side in (0, 1):
                sent, back, s = loop(board, side, seconds / 2, samples)
                first = align(sent, back)
                n = min(len(back), len(sent) - first)
                wrong = np.flatnonzero(back[:n] != sent[first:first + n]) if first >= 0 else np.arange(n)
                ok &= len(wrong) == 0
                print(f"{'PASS' if len(wrong) == 0 else 'FAIL'}: {['left', 'right'][side]}, {n} frames, {len(wrong)} wrong"
                      + (f", first at {wrong[0]}" if len(wrong) else "") + f", {s['play_waiting']} frames waiting")
            for db in (-20.0, -45.5):
                volume.set_db(db)
                sent, back, s = loop(board, 0, 1.5, samples)
                first = align(sent, back)
                x, y = sent[first:first + len(back)] * 1.0, back * 1.0
                gain = 20 * np.log10(np.dot(x, y) / np.dot(x, x))
                good = abs(gain - db) < 0.01
                ok &= good
                print(f"{'PASS' if good else 'FAIL'}: volume {db} dB gives {gain:.3f} dB")
            volume.set_mute(True)
            _, back, _ = loop(board, 0, 1, samples)
            ok &= not back.any()
            print(f"{'PASS' if not back.any() else 'FAIL'}: muted is silent")
        finally:
            volume.set_db(before[0])
            volume.set_mute(before[1])
        s = board.status()
        lost, jumps = (s[k] - at_start[k] for k in ("play_dropouts", "usb_resyncs"))
        ok &= lost == 0 and jumps == 0
        print(f"{'PASS' if lost == 0 and jumps == 0 else 'FAIL'}: {lost} dropouts, {jumps} jumps in the recording, {s['usb_missed']} missed, {s['late_blocks']} late")
    sys.exit(not ok)
