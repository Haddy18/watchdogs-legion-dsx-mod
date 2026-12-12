"""Read the DSX virtual DualShock 4 (054C:05C4) and report which report bytes
change, so we know where L2 and R2 are.

Press L2 a few times, then R2, then both.  CTRL+C or the timer stops it.
"""

import sys
import time

import hid

VENDOR = 0x054C
DS4 = 0x05C4
DUALSENSE = (0x0CE6, 0x0DF2)


def main():
    seconds = float(sys.argv[1]) if len(sys.argv) > 1 else 12.0
    infos = [d for d in hid.enumerate() if d["vendor_id"] == VENDOR]
    if not infos:
        print("no Sony pad visible")
        return
    for d in infos:
        print("visible: pid=%04X usage=%s iface=%s"
              % (d["product_id"], d.get("usage_page"), d.get("interface_number")))

    target = None
    for d in infos:
        if d["product_id"] in [DS4, 0x09CC] + list(DUALSENSE):
            target = d
            break
    if target is None:
        print("no pad with a known product id")
        return

    dev = hid.device()
    dev.open_path(target["path"])
    print("reading pid=%04X for %.0f s" % (target["product_id"], seconds))

    low = {}
    high = {}
    ids = {}
    started = time.monotonic()
    while time.monotonic() - started < seconds:
        data = dev.read(128, 100)
        if not data:
            continue
        ids[data[0]] = ids.get(data[0], 0) + 1
        for i, value in enumerate(data):
            if i not in low:
                low[i], high[i] = value, value
            else:
                low[i] = min(low[i], value)
                high[i] = max(high[i], value)
    dev.close()

    print("report ids:", {hex(k): v for k, v in ids.items()})
    for i in sorted(low):
        if high[i] != low[i]:
            print("byte %2d: %3d .. %3d" % (i, low[i], high[i]))


if __name__ == "__main__":
    main()
