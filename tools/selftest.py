"""Send one of each instruction and print what DSX replies.

    python tools/selftest.py

Leaves the controller back on the user settings.
"""

import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import dsx

client = dsx.DSX()

print("status:", "ok" if client.connected() else "no controller")

print("left trigger FEEDBACK:", client.send(
    [{"type": 1, "parameters": [0, dsx.SIDE_LEFT, dsx.FEEDBACK, 2, 3]}]))
time.sleep(0.2)
print("right trigger WEAPON:", client.send(
    [{"type": 1, "parameters": [0, dsx.SIDE_RIGHT, dsx.WEAPON, 2, 6, 6]}]))
time.sleep(0.2)
print("haptic:", client.send(
    [{"type": 10, "parameters": [0, 1, dsx.SINE, 160, 60, 200]}]))
time.sleep(0.3)
print("rumble:", client.send([{"type": 9, "parameters": [0, 60, 40, 200]}]))
time.sleep(0.3)
print("light:", client.send([{"type": 2, "parameters": [0, 0, 60, 140, 120]}]))
time.sleep(0.3)
print("reset:", client.reset())
