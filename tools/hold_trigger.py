"""Repeat one trigger effect for N seconds, to see if the in-game state
overwrites a single packet.

Usage: python tools/hold_trigger.py <seconds> [mode] [values...]
Default: 20 s, mode 21 (FEEDBACK), values 5 8, both triggers.
"""

import socket
import sys
import time

ADDRESS = ("127.0.0.1", 6969)
INTERVAL = 0.2


def send(packet):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.sendto(packet.encode(), ADDRESS)
    sock.close()


def trigger_packet(side, mode, values):
    numbers = ",".join(str(v) for v in [0, side, mode] + list(values))
    return "{\"instructions\":[{\"type\":1,\"parameters\":[%s]}]}" % numbers


def main():
    seconds = float(sys.argv[1]) if len(sys.argv) > 1 else 20.0
    mode = int(sys.argv[2]) if len(sys.argv) > 2 else 21
    with_haptics = len(sys.argv) > 3 and sys.argv[-1] == "haptics"
    numbers = sys.argv[3:-1] if with_haptics else sys.argv[3:]
    values = [int(v) for v in numbers] if numbers else [5, 8]
    packets = [trigger_packet(1, mode, values), trigger_packet(2, mode, values)]
    if with_haptics:
        packets.append("{\"instructions\":[{\"type\":10,\"parameters\":[0,1,4,140,95,35]}]}")
    print("repeating mode %d %s for %.0f s every %.0f ms"
          % (mode, values, seconds, INTERVAL * 1000))
    started = time.monotonic()
    count = 0
    while time.monotonic() - started < seconds:
        for packet in packets:
            send(packet)
            count += 1
        time.sleep(INTERVAL)
    send("{\"instructions\":[{\"type\":7,\"parameters\":[0]}]}")
    print("sent %d packets, cleared" % count)


if __name__ == "__main__":
    main()
