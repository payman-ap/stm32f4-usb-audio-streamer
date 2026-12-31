"""Starts and stops PC sound (silence) over and over and changes a setting after each time.
The board once stopped accepting settings after about 165 starts (see USBD_LL_Init in
src/usbd_conf.c), so let it run for at least a minute.

  python test_start_stop.py [seconds]
"""
import sys
import threading
import time

import numpy as np

import test_play as t
from control import Board

x = np.zeros((48000, 2), np.int32)
sec = float(sys.argv[1]) if len(sys.argv) > 1 else 60
n, worst, T0 = 0, 0, time.time()
with Board() as b:
    gain = b.settings()["gain"]
    while time.time() - T0 < sec:
        n += 1
        stop, err = threading.Event(), []
        th = threading.Thread(target=t.play, args=(x, stop, err))
        th.start()
        time.sleep(0.03 + 0.001 * (n % 17))
        stop.set()
        th.join()
        if err:
            sys.exit(f"FAIL: playing, after {n} starts: {err[0]}")
        T = time.time()
        try:
            b.set("gain", gain - n % 2 if gain else n % 2)
        except OSError as e:
            sys.exit(f"FAIL: the board accepts no settings after {n} starts: {e}")
        worst = max(worst, time.time() - T)
    b.set("gain", gain)
print(f"PASS: {n} starts and stops, slowest setting {1000 * worst:.0f} ms")
