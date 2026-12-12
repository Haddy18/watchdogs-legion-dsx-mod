"""Send the same packet set the in-game mod sends, every 200 ms.

If the controller feels resistance from here but not from the game, the
difference is the sender process, not the packets.
"""

import socket
import sys
import time

ADDRESS = ("127.0.0.1", 6969)
INTERVAL = 0.2

PACKETS = [
    "{\"instructions\":[{\"type\":1,\"parameters\":[0,1,21,2,4]}]}",
    "{\"instructions\":[{\"type\":1,\"parameters\":[0,2,22,4,7,8]}]}",
    "{\"instructions\":[{\"type\":10,\"parameters\":[0,1,4,140,95,35]}]}",
    "{\"instructions\":[{\"type\":2,\"parameters\":[0,0,60,140,120]}]}",
]


def main():
    seconds = float(sys.argv[1]) if len(sys.argv) > 1 else 15.0
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    print("sending the mod's %d packets every %.0f ms for %.0f s"
          % (len(PACKETS), INTERVAL * 1000, seconds))
    started = time.monotonic()
    count = 0
    while time.monotonic() - started < seconds:
        for packet in PACKETS:
            sock.sendto(packet.encode(), ADDRESS)
            count += 1
        time.sleep(INTERVAL)
    sock.sendto(b"{\"instructions\":[{\"type\":7,\"parameters\":[0]}]}", ADDRESS)
    sock.close()
    print("sent %d packets, cleared" % count)


if __name__ == "__main__":
    main()
