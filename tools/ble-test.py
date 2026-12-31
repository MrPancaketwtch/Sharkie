#!/usr/bin/env python3
"""Sharkie per Bluetooth testen (Protokoll: docs/ble.md).

    pip install bleak
    python tools/ble-test.py                       # verbinden, Status laufend anzeigen
    python tools/ble-test.py '{"cmd":"rdm.list"}'  # Befehl schicken, Antwort anzeigen

Beim ersten Verbinden zeigt Sharkie einen 6-stelligen Code; das Betriebssystem fragt
danach (Windows/macOS: Kopplungsdialog, Linux: bluetoothctl-Agent muss laufen).
"""
import asyncio
import json
import sys

from bleak import BleakClient, BleakScanner

SERVICE = "53480001-b1e0-4c8e-9a6b-2f3d0c1e7a10"
INFO = "53480002-b1e0-4c8e-9a6b-2f3d0c1e7a10"
STATUS = "53480003-b1e0-4c8e-9a6b-2f3d0c1e7a10"
CMD = "53480005-b1e0-4c8e-9a6b-2f3d0c1e7a10"
REPLY = "53480006-b1e0-4c8e-9a6b-2f3d0c1e7a10"


class Lines:
    """Setzt Notifications zu ganzen Zeilen zusammen (eine Zeile = ein JSON)."""

    def __init__(self, label):
        self.label, self.buf = label, b""
        self.queue = asyncio.Queue()

    def __call__(self, _char, data: bytearray):
        self.buf += bytes(data)
        while b"\n" in self.buf:
            line, self.buf = self.buf.split(b"\n", 1)
            self.queue.put_nowait(json.loads(line))


async def main():
    print("Suche Sharkie ... (am Geraet: System -> Bluetooth einschalten)")
    dev = await BleakScanner.find_device_by_filter(
        lambda d, adv: SERVICE in (adv.service_uuids or []), timeout=15)
    if not dev:
        sys.exit("Kein Sharkie gefunden.")
    print(f"Gefunden: {dev.name} ({dev.address}) - verbinde, Code vom Display eingeben ...")
    async with BleakClient(dev) as client:
        try:
            await client.pair()
        except NotImplementedError:
            pass   # macOS koppelt selbst beim ersten geschützten Zugriff
        print("info:", (await client.read_gatt_char(INFO)).decode())
        status, reply = Lines("status"), Lines("reply")
        await client.start_notify(REPLY, reply)
        if len(sys.argv) > 1:
            await client.write_gatt_char(CMD, (sys.argv[1] + "\n").encode(), response=True)
            print("Antwort:", json.dumps(await asyncio.wait_for(reply.queue.get(), 10), indent=2, ensure_ascii=False))
            return
        await client.start_notify(STATUS, status)
        print("Status (Strg+C beendet):")
        while True:
            s = await status.queue.get()
            net, dmx, pw = s.get("net", {}), s.get("dmx", {}), s.get("power", {})
            print(f"  Link {'ja' if net.get('link') else 'nein'}  IP {net.get('ip', '-')} ({net.get('mode', '-')})"
                  f"  DMX {'Signal' if dmx.get('signal') else 'kein Signal'} {dmx.get('fps', 0)} fps"
                  f"  Akku {pw.get('pct', '-')}%")


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        pass
