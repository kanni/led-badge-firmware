#!/usr/bin/env python3
"""Talks to a badge with the lean firmware over USB. Linux, no dependencies.

  badge.py status              what the firmware says about itself
  badge.py console <letter>    any other console command
  badge.py upload <demo>       legacy upload over USB HID, <demo> is one of:
       counter[:frames[:speed]]   animation, a bar that moves one column a frame
       sweep[:frames[:speed]]     animation, a column sweeping left to right
       text[:columns[:speed]]     scrolling test pattern
       still                      one fixed picture
       grid                       fixed checkerboard, all LEDs in turn
  badge.py send <file>         legacy upload of a file with the raw bytes

speed is 1 to 8 as in the app. The upload is what the app sends: the message
and a guard message after it.
"""
import glob, os, sys, termios, time

W, H = 44, 11
VID_PID = "0416:5020"


def find_tty():
    for t in glob.glob("/sys/class/tty/ttyACM*"):
        try:
            dev = os.path.join(t, "device", "..")
            ids = open(dev + "/idVendor").read().strip() + ":" + open(dev + "/idProduct").read().strip()
            if ids == VID_PID and "LED Badge" in open(dev + "/product").read():
                return "/dev/" + os.path.basename(t)
        except OSError:
            pass
    sys.exit("no badge serial port found")


def find_hid():
    for h in glob.glob("/sys/class/hidraw/hidraw*"):
        ue = open(h + "/device/uevent").read()
        if "00000416:00005020" in ue and "LED Badge" in ue:
            return "/dev/" + os.path.basename(h)
    sys.exit("no badge HID device found")


def serial_number():
    for t in glob.glob("/sys/class/tty/ttyACM*"):
        try:
            dev = os.path.join(t, "device", "..")
            if "LED Badge" in open(dev + "/product").read():
                return open(dev + "/serial").read().strip()
        except OSError:
            pass
    return "?"


_tty = None


def console(cmd):
    """Sends one console command and returns the line that comes back."""
    global _tty
    if _tty is None:
        _tty = os.open(find_tty(), os.O_RDWR | os.O_NOCTTY)
        a = termios.tcgetattr(_tty)
        a[0] = a[1] = a[3] = 0          # raw
        a[6][termios.VMIN] = 0
        a[6][termios.VTIME] = 3         # 0.3 s
        termios.tcsetattr(_tty, termios.TCSANOW, a)
        # The host only starts to read a moment after the port is opened,
        # and may then get an answer that nobody collected last time
        time.sleep(0.3)
        while os.read(_tty, 256):
            pass
    os.write(_tty, cmd.encode())
    out = b""
    while not out.endswith(b"\n"):
        chunk = os.read(_tty, 256)
        if not chunk:
            break
        out += chunk
    return out.decode(errors="replace").strip()


def blocks(cols):
    """Columns (11 bit words, bit 0 on top) to blocks of 8 columns, 11 bytes."""
    cols = list(cols) + [0] * (-len(cols) % 8)
    out = bytearray()
    for i in range(0, len(cols), 8):
        for row in range(H):
            byte = 0
            for k in range(8):
                if cols[i + k] >> row & 1:
                    byte |= 0x80 >> k
            out.append(byte)
    return bytes(out)


def frames_to_cols(frames):
    cols = []
    for f in frames:
        cols += list(f) + [0, 0, 0, 0]  # every frame padded from 44 to 48
    return cols


def encode(messages):
    """messages: list of (columns, mode, speed 1..8)"""
    header = bytearray(64)
    header[0:4] = b"wang"
    body = b""
    for i, (cols, mode, speed) in enumerate(messages):
        b = blocks(cols)
        header[8 + i] = (speed - 1) << 4 | mode
        header[16 + 2 * i] = (len(b) // 11) >> 8
        header[17 + 2 * i] = (len(b) // 11) & 255
        body += b
    data = bytes(header) + body
    return data + bytes(-len(data) % 16)


def animation(frames, speed):
    last = frames[-1]
    return encode([(frames_to_cols(frames), 5, speed), (frames_to_cols([last] * 4), 5, speed)])


def demo(spec):
    name, *args = spec.split(":")
    args = [int(a) for a in args]
    if name == "counter":
        n = args[0] if args else 44
        speed = args[1] if len(args) > 1 else 5
        # column i lit in frame i, and the frame number in binary at the right
        frames = []
        for i in range(n):
            f = [0] * W
            f[i % 34] = 0x7FF
            for bit in range(8):
                if i >> bit & 1:
                    f[43 - bit] = 0x0F0
            frames.append(f)
        return animation(frames, speed)
    if name == "sweep":
        n = args[0] if args else 88
        speed = args[1] if len(args) > 1 else 8
        frames = []
        for i in range(n):
            f = [0] * W
            f[i % W] = 0x7FF
            frames.append(f)
        return animation(frames, speed)
    if name == "text":
        n = args[0] if args else 200
        speed = args[1] if len(args) > 1 else 5
        cols = [(0x7FF if c % 10 == 0 else 1 << (c % H)) for c in range(n)]
        return encode([(cols, 0, speed), ([0] * 4 * W, 5, speed)])
    if name == "still":
        f = [0x401] * W
        f[0] = f[43] = 0x7FF
        f[21] = f[22] = 0x0E0
        return encode([(frames_to_cols([f]), 4, 4), (frames_to_cols([f] * 4), 5, 4)])
    if name == "grid":
        f = [0x555 if c % 2 else 0x2AA for c in range(W)]
        g = [0x2AA if c % 2 else 0x555 for c in range(W)]
        return animation([f, g], 1)
    sys.exit("unknown demo " + name)


def send(data):
    fd = os.open(find_hid(), os.O_WRONLY)
    t0 = time.time()
    for i in range(0, len(data), 64):
        chunk = data[i:i + 64].ljust(64, b"\0")
        os.write(fd, b"\0" + chunk)  # report id 0
    os.close(fd)
    dt = time.time() - t0
    print("sent %d bytes in %.2f s, %.0f bytes/s" % (len(data), dt, len(data) / dt))


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    cmd = sys.argv[1]
    if cmd == "status":
        print("usb serial:", serial_number())
        print(console("s"))
    elif cmd == "console":
        for c in sys.argv[2:]:
            print(console(c))
    elif cmd == "upload":
        send(demo(sys.argv[2]))
    elif cmd == "send":
        send(open(sys.argv[2], "rb").read())
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
