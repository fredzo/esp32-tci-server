"""Prints the firmware log broadcast over Wi-Fi (UDP port 40002).

Needs a firmware built with CONFIG_ETS_NETLOG=y (menuconfig > esp32-tci-server).
Usage: python tools/netlog.py
"""

import re
import socket

ANSI = re.compile(r"\x1b\[[0-9;]*m")

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
sock.bind(("", 40002))
print("listening on UDP 40002")
while True:
    data, (host, _) = sock.recvfrom(512)
    print(f"[{host}] {ANSI.sub('', data.decode(errors='replace')).rstrip()}", flush=True)
