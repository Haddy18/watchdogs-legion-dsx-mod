"""Save a block of memory and compare two blocks.

    python tools/spot.py save a 1C8D0FE6000 4096
    python tools/spot.py save b 1C8D0FE6000 4096
    python tools/spot.py diff a b
"""

import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import mem

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("command", choices=["save", "diff"])
    parser.add_argument("args", nargs="+")
    parser.add_argument("--exe", default="watchdogslegion.exe")
    options = parser.parse_args()

    if options.command == "save":
        name, address, size = options.args[0], int(options.args[1], 16), int(options.args[2], 0)
        pid = mem.find_pid(options.exe)
        if not pid:
            print("game not running")
            return 1
        with mem.Process(pid) as proc:
            raw = proc.read(address, size)
        if not raw:
            print("unreadable")
            return 1
        path = os.path.join(HERE, f".spot_{name}.bin")
        open(path, "wb").write(raw)
        print(f"saved {len(raw)} bytes from {address:016X} to {path}")
        return 0

    first, second = options.args[0], options.args[1]
    a = open(os.path.join(HERE, f".spot_{first}.bin"), "rb").read()
    b = open(os.path.join(HERE, f".spot_{second}.bin"), "rb").read()
    size = min(len(a), len(b))
    shown = 0
    for offset in range(0, size - 3, 4):
        old, new = a[offset:offset + 4], b[offset:offset + 4]
        if old == new:
            continue
        old_i, new_i = struct.unpack("<i", old)[0], struct.unpack("<i", new)[0]
        old_f, new_f = struct.unpack("<f", old)[0], struct.unpack("<f", new)[0]
        if abs(new_f) > 1e7:
            new_f = 0.0
        if abs(old_f) > 1e7:
            old_f = 0.0
        print(f"+{offset:04X} int {old_i:>12} -> {new_i:<12} float {old_f:>12.3f} -> {new_f:<12.3f}")
        shown += 1
    print(f"{shown} changed 32-bit words")
    return 0


if __name__ == "__main__":
    sys.exit(main())
