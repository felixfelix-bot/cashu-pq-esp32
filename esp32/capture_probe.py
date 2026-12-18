#!/usr/bin/env python3
"""Hard-reset the ESP32-S3 on /dev/ttyACM1 (RTS pulse, DTR low) and capture the
probe's JSON output."""
import struct
import time
import fcntl

import serial

TIOCMGET = 0x5415
TIOCMSET = 0x5418
DTR = 0x002
RTS = 0x004

port = "/dev/ttyACM1"
s = serial.Serial(port, 115200, timeout=0.25, write_timeout=2.0)


def setlines(d, r):
    st = struct.unpack("I", fcntl.ioctl(s.fileno(), TIOCMGET, struct.pack("I", 0)))[0]
    st = (st | DTR) if d else (st & ~DTR)
    st = (st | RTS) if r else (st & ~RTS)
    fcntl.ioctl(s.fileno(), TIOCMSET, struct.pack("I", st))


def hard_reset():
    setlines(False, False); time.sleep(0.1)
    setlines(False, True); time.sleep(0.2)   # RTS -> EN low (reset)
    setlines(False, False); time.sleep(0.2)


hard_reset()

buf = b""
deadline = time.time() + 60
while time.time() < deadline:
    chunk = s.read(4096)
    if chunk:
        buf += chunk
        if b"free_heap_end" in buf:
            time.sleep(0.6)
            buf += s.read(8192)
            break
s.close()
text = buf.decode("utf-8", "replace")
start = text.find('{\n  "probe"')
if start == -1:
    start = text.find('"probe"')
if start == -1:
    print(text[-3000:])
else:
    print(text[max(0, start - 1):])
