"""Send one trigger effect to DSX and hold it, to test the link to the pad.

Run with the game closed or open but do not press the triggers: the effect
stays on both triggers for the whole test.
"""

import socket
import sys
import time

ADDRESS = ("127.0.0.1", 6969)
LEFT = 1
RIGHT = 2

# (name, mode, values) -- ranges from the DSX v3.1 mod example.
EFFECTS = [
    ("FEEDBACK 5/8", 21, [5, 8]),
    ("WEAPON 2/6/8", 22, [2, 6, 8]),
    ("VIBRATION 2/8/20", 23, [2, 8, 20]),
    ("SLOPE 1/9/1/8", 24, [1, 9, 1, 8]),
    ("Hardest (7)", 7, []),
]


def send(instructions):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.settimeout(0.4)
    packet = ("{\"instructions\":%s}" % _json(instructions)).encode()
    sock.sendto(packet, ADDRESS)
    try:
        data, _ = sock.recvfrom(4096)
        reply = data.decode("utf-8", "replace")
    except OSError:
        reply = "no reply"
    sock.close()
    return reply


def _json(instructions):
    parts = []
    for item in instructions:
        parts.append("{\"type\":%d,\"parameters\":[%s]}"
                     % (item["type"], ",".join(str(v) for v in item["parameters"])))
    return "[" + ",".join(parts) + "]"


def trigger(side, mode, values):
    return send([{"type": 1, "parameters": [0, side, mode] + list(values)}])


def main():
    seconds = 6
    if len(sys.argv) > 1:
        seconds = int(sys.argv[1])
    print("reply to status:", send([{"type": 0, "parameters": [0]}]))
    delay = int(sys.argv[3]) if len(sys.argv) > 3 else 0
    if delay:
        print("starting in %d s" % delay)
        time.sleep(delay)
    chosen = EFFECTS if len(sys.argv) < 3 else [EFFECTS[int(sys.argv[2])]]
    for name, mode, values in chosen:
        print("sending", name, "->", trigger(LEFT, mode, values))
        trigger(RIGHT, mode, values)
        time.sleep(seconds)
    print("clearing", trigger(LEFT, 20, []), trigger(RIGHT, 20, []))


if __name__ == "__main__":
    main()
