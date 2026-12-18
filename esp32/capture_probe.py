#!/usr/bin/env python3
"""Hard-reset the ESP32-S3 on /dev/ttyACM1 (RTS pulse) and stream the probe's
JSON output to a file, flushing every line so progress is visible while the
scalar-FAEST VOLEitH prove runs (it is slow).

Usage: capture_probe.py [timeout_seconds] [port] [outfile]
"""
import struct
import sys
import time
import fcntl

import serial

TIOCMGET = 0x5415
TIOCMSET = 0x5418
DTR = 0x002
RTS = 0x004

timeout_s = float(sys.argv[1]) if len(sys.argv) > 1 else 900.0
port = sys.argv[2] if len(sys.argv) > 2 else "/dev/ttyACM1"
outfile = sys.argv[3] if len(sys.argv) > 3 else "/tmp/vl_capture.txt"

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

out = open(outfile, "wb", buffering=0)
deadline = time.time() + timeout_s
done = False
while time.time() < deadline and not done:
    try:
        chunk = s.read(4096)
    except serial.SerialException as e:
        out.write(("\n[CAPTURE: serial exception: %s]\n" % e).encode())
        break
    if chunk:
        out.write(chunk)
        if b"free_heap_end" in chunk or b'"error"' in chunk:
            done = True
time.sleep(0.5)
try:
    s.close()
except Exception:
    pass
out.close()
print("captured %d bytes -> %s" % (len(open(outfile, "rb").read()), outfile))
