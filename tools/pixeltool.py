"""Look at a pixel clock on USB without looking at its glass.

    python3 tools/pixeltool.py info                  one status line
    python3 tools/pixeltool.py shot                  the 32 x 8 picture on the LEDs, as text
    python3 tools/pixeltool.py press left|middle|right|hold
    python3 tools/pixeltool.py play low|high|nodata  its sounds, out loud (a press stops a ring)
    python3 tools/pixeltool.py watch SECONDS         everything the clock prints
    python3 tools/pixeltool.py improv                what the install page asks: state, info, networks

Needs pyserial. SS_PIXEL_PORT names the port when there are several. Opening
the port does not restart the clock.
"""
import glob
import os
import sys
import time

import serial

INKS = " gar#c.b"   # off, green, amber, red, white, clock grey, grey, brand


def connect():
    port = os.environ.get("SS_PIXEL_PORT") or next(iter(glob.glob("/dev/cu.usbserial*") + glob.glob("/dev/cu.wchusbserial*")), None)
    if not port:
        sys.exit("no USB serial port: is the clock plugged in and switched on?")
    # Both control lines stay as the system sets them on open: clearing them one
    # after the other passes through the state that restarts the clock.
    s = serial.Serial(port, 115200, timeout=0.2)
    time.sleep(0.1)
    return s


def lines(s, seconds):
    end, buf = time.time() + seconds, b""
    while time.time() < end:
        buf += s.read(512)
        while b"\n" in buf:
            line, buf = buf.split(b"\n", 1)
            yield line.decode("utf-8", "replace").rstrip("\r")


def ask(s, line, until, seconds=3):
    s.write(b"\n" + line.encode() + b"\n")
    out = []
    for got in lines(s, seconds):
        out.append(got)
        if got.startswith(until):
            return out
    sys.exit("no answer from the clock")


def packet(kind, data):
    p = b"IMPROV\x01" + bytes([kind, len(data)]) + data
    return p + bytes([sum(p) & 255]) + b"\n"


def improv(s, command, data=b"", seconds=8, many=False):
    """Sends one command as the install page does; returns (states, errors, results)."""
    s.write(packet(3, bytes([command, len(data)]) + data))
    end, buf, states, errors, results = time.time() + seconds, b"", [], [], []
    while time.time() < end:
        buf += s.read(512)
        while True:
            i = buf.find(b"IMPROV\x01")
            if i < 0 or len(buf) < i + 9 or len(buf) < i + 10 + buf[i + 8]:
                break
            n = buf[i + 8]
            p, buf = buf[i:i + 10 + n], buf[i + 10 + n:]
            if sum(p[:-1]) & 255 != p[-1]:
                continue
            kind, d = p[7], p[9:9 + n]
            if kind == 1:
                states.append(d[0])
            elif kind == 2 and d[0]:
                errors.append(d[0])
                return states, errors, results
            elif kind == 4 and d[0] == command:
                row, at = [], 2
                while at < 2 + d[1]:
                    row.append(d[at + 1:at + 1 + d[at]].decode("utf-8", "replace"))
                    at += 1 + d[at]
                if many and not row:
                    return states, errors, results
                results.append(row)
                if not many:
                    return states, errors, results
    return states, errors, results


def main():
    what = sys.argv[1] if len(sys.argv) > 1 else "info"
    s = connect()
    if what == "info":
        print(ask(s, "info", "INFO")[-1])
    elif what == "shot":
        got = ask(s, "shot", "END")
        at = next(i for i, l in enumerate(got) if l.startswith("SHOT"))
        print("level", got[at].split()[1])
        for row in got[at + 1:at + 9]:
            print("|" + "".join(INKS[int(c)] for c in row) + "|")
    elif what in ("press", "play"):
        s.write(b"\n" + what.encode() + b" " + sys.argv[2].encode() + b"\n")
        time.sleep(0.3)
    elif what == "watch":
        for line in lines(s, float(sys.argv[2])):
            print(line, flush=True)
    elif what == "improv":
        states, _, _ = improv(s, 2, seconds=1.5)
        print("state", states)
        print("info", improv(s, 3)[2])
        nets = improv(s, 4, seconds=15, many=True)[2]
        print("networks", len(nets), "signal", [n[1] for n in nets])
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
