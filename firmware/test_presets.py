"""Checks the presets on the real board. Own presets and settings are put back afterwards.

  python test_presets.py            saving, using and deleting
  python test_presets.py --restart  also restarts the board with the ST-Link: presets must stay
  python test_presets.py --fill     also fills the storage, so that the board erases it at the
                                    restart (each time wears the flash a little: it lasts for
                                    about 10,000 times)
"""
import glob
import random
import struct
import subprocess
import sys
import time

from control import NAMES, Board

failures = 0
random.seed(1)
OUTSIDE = ["front", "trim", "mute", "monitor", "test"]  # never part of a preset
EQ = [n for n in NAMES if n.startswith("eq") and n != "eq"]
OWN = range(4, 10)


def check(name, ok):
    global failures
    failures += not ok
    print("ok   " if ok else "FAIL ", name, flush=True)


def set_random(b):
    b.set("mode", random.choice(["mic1", "mic2", "beam", "directional"]))
    b.set("voice", random.choice(["normal", "deep", "high", "robot", "radio", "cave", "anonymous"]))
    for name, low, high in [("angle", -90, 90), ("gain", 0, 40), ("noise", 0, 30), ("sounds", 0, 100), ("eq", 0, 1)] + [(k, -12, 12) for k in EQ]:
        b.set(name, random.randint(low, high))
    return b.settings()


def restart():
    tool = sorted(glob.glob("C:/ST/STM32CubeIDE/STM32CubeIDE/plugins/*cubeprogrammer*/tools/bin/STM32_Programmer_CLI.exe"))[-1]
    subprocess.run([tool, "-q", "-c", "port=SWD", "mode=HOTPLUG", "-rst"], check=True, capture_output=True)
    time.sleep(8)


def write_back(presets, settings):
    with Board() as b:
        for i in OWN:
            p = presets[i]
            if b.preset(i) == p:
                continue
            for name, value in p["values"].items():
                b.set_raw(NAMES.index(name), value)
            b.save_preset(i, p["name"])
        for name, value in settings.items():
            b.set(name, value)
        check("own presets and settings are back", b.settings() == settings and [q["name"] for q in b.presets()] == [q["name"] for q in presets])


with Board() as b:
    settings, before = b.settings(), b.presets()
wanted = {}
try:
    with Board() as b:
        # Ready-made ones
        for i in range(4):
            old = set_random(b)
            b.use_preset(i)
            new, p = b.settings(), b.preset(i)
            raw = {n: v for n, v in zip(NAMES, struct.unpack_from(f"<{len(NAMES)}h", b._get(2), 3))}
            check(f"{p['name']}: sets its values and nothing else",
                  p["ready"] and all(raw[n] == v for n, v in p["values"].items()) and all(new[n] == old[n] for n in NAMES if n not in p["values"]))
        old = b.presets()[:4]
        b.save_preset(0, "Mine")
        b.save_preset(3, "")
        b.save_preset(10, "Outside")
        b.save_preset(-1, "Outside")
        b.use_preset(10)
        b.use_preset(-1)
        check("ready-made ones cannot be changed", b.presets()[:4] == old)

        # Own ones: all places, saved without a pause
        names = ["Work", "Évening, ünter 4", "x" * 60, "日本語" * 5, "  a\tb", "6"]
        for i, name in zip(OWN, names):
            wanted[i] = set_random(b)
            b.save_preset(i, name)
        got = [b.preset(i)["name"] for i in OWN]
        check("names", got == ["Work", "Évening, ünter 4", "x" * 27, "日本語" * 3, "  a b", "6"])
        for i in OWN:
            other = set_random(b)
            b.set("trim", 1.5)
            b.set("front", 2)
            b.set("mute", 1)
            b.use_preset(i)
            now = b.settings()
            ok = all(now[n] == wanted[i][n] for n in NAMES if n not in OUTSIDE)
            check(f"own preset {i}: all values, but not matching and mute", ok and now["trim"] == 1.5 and now["front"] == "2" and now["mute"] == 1)
        b.set("mute", 0)
        b.save_preset(5, "")
        now = b.settings()
        b.use_preset(5)
        check("deleted: free again, and using it does nothing", b.preset(5)["name"] == "" and b.settings() == now)
        stored = b.presets()

    if "--restart" in sys.argv or "--fill" in sys.argv:
        time.sleep(3)  # settings are saved after 2 s
        with Board() as b:
            now = b.settings()
        restart()
        with Board() as b:
            check("after a restart: presets are the same", b.presets() == stored)
            check("after a restart: settings are the same", {**now, "mute": 0} == b.settings())
    if "--fill" in sys.argv:
        with Board() as b:
            count, n, end = b._get(2)[3 + 2 * len(NAMES)], 0, time.time() + 60
            while time.time() < end:  # quick saves are written together, so it takes more than 2048
                b.save_preset(9, f"Number {n}")
                new = b._get(2)[3 + 2 * len(NAMES)]
                if new == count:
                    break
                count = new
                n += 1
            check(f"storage is full after {n} more: refuses, and says so", time.time() < end and b.preset(9)["name"] == f"Number {n - 1}")
            stored, now = b.presets(), b.settings()
        time.sleep(1)
        restart()
        with Board() as b:
            check("after erasing: presets are the same", b.presets() == stored)
            check("after erasing: settings are the same", b.settings() == now)
            b.save_preset(9, "Room again")
            check("after erasing: there is room again", b.preset(9)["name"] == "Room again")
        restart()
        with Board() as b:
            check("and after one more restart", b.presets()[:9] == stored[:9] and b.preset(9)["name"] == "Room again" and b.settings() == now)
finally:
    write_back(before, settings)

print("FAILED" if failures else "ALL PASSED")
sys.exit(bool(failures))
