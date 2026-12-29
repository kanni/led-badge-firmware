#!/usr/bin/env python3
"""Talks to the badge over Bluetooth, as the app does. Needs bleak.

  ble.py scan                  list badges in range
  ble.py upload <demo>         legacy upload on FEE1, <demo> as in badge.py
  ble.py live [seconds]        live mode on F057: a column sweeping across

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
    badges = await find()
    if not badges:
        sys.exit("no badge found. Is Bluetooth on (KEY2)?")
    dev, name, rssi = max(badges, key=lambda b: b[2])
    print("connecting to %s %s (%d dBm)" % (name, dev.address, rssi))
    client = BleakClient(dev)
    await client.connect()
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
    elif cmd == "live":
        asyncio.run(live(float(sys.argv[2]) if len(sys.argv) > 2 else 5))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
