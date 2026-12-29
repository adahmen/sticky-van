#!/usr/bin/env python3
"""Schreibt die Werbepakete von Mopeka-Standard-Sensoren am Mac mit.

Aufruf:  logs/venv-bleak/bin/python tools/mopeka_record.py NAME [Sekunden]

Aufgezeichnet werden Pakete mit Herstellerkennung 0x000D (23 Datenbytes) oder
Dienst 0xADA0, nur nach logs/. Braucht bleak und die Bluetooth-Freigabe von
macOS für das Terminal. Auf unserem Mac kam damit nichts an; die bisher
verglichenen Pakete hat der Sticky selbst aufgezeichnet.
"""
import asyncio
import datetime
import pathlib
import sys

from bleak import BleakScanner

COMPANY = 0x000D
LENGTH = 23
SERVICE = "0000ada0-0000-1000-8000-00805f9b34fb"


async def record(name, seconds):
    logs = pathlib.Path(__file__).resolve().parent.parent / "logs"
    logs.mkdir(exist_ok=True)
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    path = logs / f"mopeka-mac-{name}-{stamp}.tsv"
    count = {}
    pressed = set()
    with path.open("w") as out:
        out.write("zeit\tgeraet\trssi\tdienst\tdaten\n")

        def heard(device, data):
            payload = data.manufacturer_data.get(COMPANY)
            service = SERVICE in data.service_uuids or SERVICE in data.service_data
            if not (service or (payload is not None and len(payload) == LENGTH)):
                return
            now = datetime.datetime.now().isoformat(timespec="milliseconds")
            raw = payload.hex() if payload is not None else ""
            out.write(f"{now}\t{device.address}\t{data.rssi}\t{int(service)}\t{raw}\n")
            out.flush()
            key = device.address[-4:]
            count[key] = count.get(key, 0) + 1
            button = payload is not None and len(payload) == LENGTH and payload[3] & 0x80
            if button and key not in pressed:
                print(f"  Knopf gedrückt: Gerät …{key}, {data.rssi} dBm", flush=True)
            if button:
                pressed.add(key)
            else:
                pressed.discard(key)

        async with BleakScanner(detection_callback=heard):
            for elapsed in range(1, seconds + 1):
                await asyncio.sleep(1)
                if elapsed % 15 == 0:
                    seen = ", ".join(f"…{k}: {v}" for k, v in count.items()) or "noch nichts"
                    print(f"{elapsed:4d} s  Pakete {seen}", flush=True)
    print(f"Gespeichert in {path}")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    asyncio.run(record(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 190))
