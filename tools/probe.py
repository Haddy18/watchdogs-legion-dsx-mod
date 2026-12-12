"""Check the two halves of the mod: DSX and the controller.

    python tools/probe.py
"""

import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import dsx
import pad


def main():
    client = dsx.DSX()
    print("DSX:")
    print(json.dumps(client.status(), indent=2))

    print("\nPads found:")
    for path, product in pad.find_pads():
        print(f"  PID={product:04X} {path}")

    reader = pad.PadReader().start()
    print("\nReading for 5 s (press L2 / R2):")
    end = time.time() + 5
    last = None
    while time.time() < end:
        state = reader.snapshot()
        line = (f"L2={state.l2:3d} R2={state.r2:3d} "
                f"LX={state.lx:3d} LY={state.ly:3d} RX={state.rx:3d} RY={state.ry:3d} "
                f"buttons={sorted(state.buttons)}")
        if line != last:
            print(line)
            last = line
        time.sleep(0.05)
    reader.stop()
    print("connected:", reader.snapshot().connected)


if __name__ == "__main__":
    main()
