"""Show the bytes around an address as int32 and float32 values.

    python tools/dump.py 1C8D0FE6F94 --before 256 --after 256
"""

import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import mem


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("address")
    parser.add_argument("--before", type=int, default=0x100)
    parser.add_argument("--after", type=int, default=0x100)
    parser.add_argument("--exe", default="watchdogslegion.exe")
    args = parser.parse_args()

    pid = mem.find_pid(args.exe)
    if not pid:
        print("game not running")
        return 1
    address = int(args.address, 16)
    start = address - args.before
    size = args.before + args.after
    with mem.Process(pid) as proc:
        raw = proc.read(start, size)
    if not raw:
        print("unreadable")
        return 1
    for offset in range(0, len(raw) - 3, 4):
        chunk = raw[offset:offset + 4]
        as_int = struct.unpack("<i", chunk)[0]
        as_float = struct.unpack("<f", chunk)[0]
        mark = "  <<<" if start + offset == address else ""
        if as_int == 0 and not (0.0001 < abs(as_float) < 1e6):
            continue
        print(f"{(start + offset):016X} int={as_int:<12} float={as_float:<14.4f}{mark}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
