#!/usr/bin/env python3
"""Talks to the badge over Bluetooth, as the app does. Needs bleak.

  ble.py scan                  list badges in range
  ble.py upload <demo>         legacy upload on FEE1, <demo> as in badge.py
  ble.py clips <demo|file> [r] new upload on F057: wave, ball, sweep, mix, long
                               or a file with a container. r: write with response
  ble.py live [seconds]        live mode on F057: a column sweeping across
  ble.py live16 [seconds]      live mode with 16 levels: a soft wave

Switch Bluetooth on with KEY2 first.
"""
import asyncio, os, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import badge
from bleak import BleakClient, BleakScanner

FEE1 = "0000fee1-0000-1000-8000-00805f9b34fb"
F056 = "0000f056-0000-1000-8000-00805f9b34fb"
F057 = "0000f057-0000-1000-8000-00805f9b34fb"


async def find():
    found = await BleakScanner.discover(timeout=6, return_adv=True)
    out = []
    for dev, adv in found.values():
        name = adv.local_name or dev.name or ""
        if name.startswith("LED Badge") or name == "LSLED":
            out.append((dev, name, adv.rssi))
    return out


async def connect():
    # Seen with BlueZ: every other attempt to connect times out, and the
    # device is forgotten after that. So scan again and try again.
    for attempt in range(4):
        badges = await find()
        if not badges:
            if attempt == 3:
                sys.exit("no badge found. Is Bluetooth on (KEY2)?")
            continue
        dev, name, rssi = max(badges, key=lambda b: b[2])
        print("connecting to %s %s (%d dBm)" % (name, dev.address, rssi))
        client = BleakClient(dev)
        try:
            await client.connect(timeout=8)
            break
        except Exception as e:
            if attempt == 3:
                raise
            print("  no connection (%s), trying again" % type(e).__name__)
    try:    # BlueZ only tells the MTU when asked like this
        await client._backend._acquire_mtu()
    except Exception:
        pass
    return client


async def upload(spec):
    data = badge.demo(spec)
    client = await connect()
    t0 = time.time()
    for i in range(0, len(data), 16):
        await client.write_gatt_char(FEE1, data[i:i + 16], response=True)
    dt = time.time() - t0
    print("sent %d bytes in %.2f s, %.0f bytes/s" % (len(data), dt, len(data) / dt))
    await client.disconnect()


async def clips(spec, with_response=False):
    import zlib
    data = badge.clip_demo(spec) if not os.path.exists(spec) else open(spec, "rb").read()
    client = await connect()
    answers = asyncio.Queue()
    await client.start_notify(F056, lambda _, d: answers.put_nowait(bytes(d)))

    async def ask(cmd):
        await client.write_gatt_char(F057, cmd, response=True)
        while True:
            a = await asyncio.wait_for(answers.get(), 10)
            if a[0] == cmd[0]:
                return a
            print("  badge:", a.hex())

    caps = await ask(b"\x10")
    largest = int.from_bytes(caps[4:6], "little")
    print("protocol %d, %d levels, largest write %d, room for %d bytes, firmware %s"
          % (caps[2], caps[3], largest, int.from_bytes(caps[6:10], "little"),
             caps[10:18].decode(errors="replace")))
    largest = min(largest, client.mtu_size - 3)
    a = await ask(b"\x11" + len(data).to_bytes(4, "little")
                  + zlib.crc32(data).to_bytes(4, "little"))
    if a[1]:
        sys.exit("begin refused: %d" % a[1])
    t0 = time.time()
    step = largest - 5
    for o in range(0, len(data), step):
        await client.write_gatt_char(F057, b"\x12" + o.to_bytes(4, "little") + data[o:o + step],
                                     response=with_response)
        if not answers.empty():
            sys.exit("data refused: " + answers.get_nowait().hex())
    a = await ask(b"\x13")
    dt = time.time() - t0
    print("commit: %d. %d bytes in %.2f s, %.0f bytes/s, pieces of %d"
          % (a[1], len(data), dt, len(data) / dt, step))
    await client.disconnect()


async def live(seconds):
    client = await connect()
    answers = []
    await client.start_notify(F056, lambda _, d: answers.append(bytes(d)))
    await client.write_gatt_char(F057, b"\x02\x00", response=True)
    t0 = time.time()
    n = 0
    while time.time() - t0 < seconds:
        cols = [0] * 44
        cols[n % 44] = 0x7FF
        frame = b"\x03" + b"".join(c.to_bytes(2, "little") for c in cols)
        await client.write_gatt_char(F057, frame, response=False)
        n += 1
        await asyncio.sleep(0.02)
    dt = time.time() - t0
    await client.write_gatt_char(F057, b"\x02\x01", response=True)
    await asyncio.sleep(0.3)
    print("%d frames in %.1f s, %.1f a second. Answers: %d, refused: %d"
          % (n, dt, n / dt, len(answers), sum(1 for a in answers if a != b"\x00")))
    await client.disconnect()


async def live16(seconds):
    """Live mode with 16 levels: a soft wave, sent as fast as it goes"""
    import math
    client = await connect()
    refused = []
    await client.start_notify(F056, lambda _, d: refused.append(bytes(d)) if d[0] else None)
    await client.write_gatt_char(F057, b"\x02\x00", response=True)
    per = (min(93, client.mtu_size - 3) - 2) // 6
    t0 = time.time()
    n = 0
    while time.time() - t0 < seconds:
        px = [[round(7.5 + 7.5 * math.sin(c / 5 + r / 4 + n / 6)) for r in range(11)]
              for c in range(44)]
        frame = badge.frame_4bpp(px)
        for c in range(0, 44, per):
            await client.write_gatt_char(F057, bytes([4, c]) + frame[c * 6:(c + per) * 6],
                                         response=False)
        n += 1
        await asyncio.sleep(float(os.environ.get("GAP", "0.01")))
    dt = time.time() - t0
    await client.write_gatt_char(F057, b"\x02\x01", response=True)
    await asyncio.sleep(0.3)
    print("%d frames in %.1f s, %.1f a second, %d columns a write, refused: %d"
          % (n, dt, n / dt, per, len(refused)))
    await client.disconnect()


async def scan():
    for dev, name, rssi in await find():
        print(dev.address, name, rssi, "dBm")


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    cmd = sys.argv[1]
    if cmd == "scan":
        asyncio.run(scan())
    elif cmd == "upload":
        asyncio.run(upload(sys.argv[2]))
    elif cmd == "clips":
        asyncio.run(clips(sys.argv[2], len(sys.argv) > 3))
    elif cmd == "live16":
        asyncio.run(live16(float(sys.argv[2]) if len(sys.argv) > 2 else 5))
    elif cmd == "live":
        asyncio.run(live(float(sys.argv[2]) if len(sys.argv) > 2 else 5))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
