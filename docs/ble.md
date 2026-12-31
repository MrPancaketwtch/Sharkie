# Bluetooth-Schnittstelle (BLE) – Protokoll Version 1

Damit kann eine Handy-App (oder ein PC-Programm) Sharkie auslesen und bedienen.
Bluetooth ist beim Start **aus** und wird am Gerät unter **System → Bluetooth (App)**
eingeschaltet. Sharkie erscheint dann als `Sharkie-XXXX` (Ende der MAC-Adresse, wie der
WLAN-Hotspot).

## Sicherheit und Kopplung

- Alle Merkmale verlangen eine **verschlüsselte, authentifizierte** Verbindung
  (LE Secure Connections, Passkey).
- Beim ersten Verbinden fordert Sharkie die Kopplung an und zeigt einen **6-stelligen Code**
  auf dem Display. Der wird am Handy eingegeben. Ohne Code wird die Verbindung getrennt.
- Die Kopplung wird gespeichert (höchstens 3 Geräte, das älteste fällt raus). Danach geht
  das Verbinden ohne Code.
- Es kann immer nur ein Handy gleichzeitig verbunden sein.
- Während ein Firmware-Update installiert wird, schaltet Sharkie Bluetooth aus (Speicher).

## Dienst und Merkmale

Dienst-UUID: `53480001-b1e0-4c8e-9a6b-2f3d0c1e7a10`

| UUID | Name | Eigenschaften | Inhalt |
|---|---|---|---|
| `53480002-b1e0-4c8e-9a6b-2f3d0c1e7a10` | info | lesen | JSON: Name, Version, MAC, Protokollversion |
| `53480003-b1e0-4c8e-9a6b-2f3d0c1e7a10` | status | lesen, notify (1×/s) | JSON: Zustand, siehe unten |
| `53480004-b1e0-4c8e-9a6b-2f3d0c1e7a10` | dmx | notify (5×/s) | binär: DMX-Werte |
| `53480005-b1e0-4c8e-9a6b-2f3d0c1e7a10` | cmd | schreiben | JSON-Befehl |
| `53480006-b1e0-4c8e-9a6b-2f3d0c1e7a10` | reply | notify | JSON-Antwort auf Befehle |

Tipp: Nach dem Verbinden eine große MTU anfordern (Android: `requestMtu(517)`, iOS macht
das selbst). Dann passen die Nachrichten in weniger Pakete.

### Rahmen für status und reply

Jede Nachricht ist **eine Zeile JSON mit `\n` am Ende**. Ist sie länger als ein Paket
(MTU − 3 Bytes), kommt sie in mehreren Notifications: einfach aneinanderhängen, bis `\n`
kommt. Lesen (`read`) von *status* liefert das JSON ohne `\n` am Stück.

### dmx

Jede Notification: 2 Bytes Startkanal (big endian, 1…512), danach die Werte ab diesem
Kanal. Ein kompletter Satz (alle 512 Kanäle) kommt alle 200 ms, je nach MTU in 3 bis 26
Paketen. Gesendet werden die empfangenen Werte am XLR-Eingang, oder die gesendeten,
wenn Sharkie selbst sendet (`status.dmx.mode` = `"tx"`).

### status (Beispiel)

```json
{"net":{"link":true,"speed":100,"ip":"192.168.1.57","mask":"255.255.255.0","gw":"192.168.1.1","mode":"dhcp"},
 "switch":{"name":"SW-Buehne-01","port":"Gi1/0/12","vlan":20,"poeW":7.6},
 "dmx":{"mode":"rx","signal":true,"fps":44,"slots":512},
 "route":{"mode":"off","target":"xlr","proto":"artnet","universe":0},
 "artnet":2,"sacn":1,
 "power":{"pct":65,"volts":3.90,"ext":false},
 "ping":{"run":true,"ip":"192.168.1.1","sent":12,"recv":12,"ms":1},
 "update":{"state":"aktuell","latest":"0.6.7"},
 "rdm":{"busy":false,"count":3}}
```

Felder fehlen, wenn es nichts dazu gibt (z. B. `switch` ohne LLDP/CDP, `ping` vor dem
ersten Ping). `net.mode`: `dhcp`, `apipa` oder `static`. `route.mode`: `off`, `send`,
`net2dmx`, `dmx2net`.

## Befehle (cmd)

Ein JSON-Objekt mit `"cmd"`, optional `"id"` (kommt in der Antwort zurück). Das
Zeilenende `\n` ist optional, lange Befehle dürfen auf mehrere Schreibvorgänge verteilt
werden (bis 4 KB). Antwort auf *reply*: `{"id":…,"ok":true}` oder
`{"id":…,"ok":false,"err":"…"}`, bei Abfragen mit den Daten im selben Objekt.

| Befehl | Felder | Wirkung |
|---|---|---|
| `info` | – | Antwort wie das Merkmal *info* |
| `status` | – | Antwort wie das Merkmal *status* |
| `dmx.set` | `ch` (1…512), `val` (0…255) **oder** `vals` (Liste ab `ch`) | Werte zum Senden setzen |
| `dmx.all` | `val` | alle 512 Sende-Werte setzen |
| `send.start` | `target`: `xlr`/`net`/`both`, optional `proto`: `artnet`/`sacn`, `universe` | manuell senden starten |
| `bridge.start` | `dir`: `net2dmx`/`dmx2net`, `proto`, optional `universe` | Bridge starten |
| `stop` | – | Senden/Bridge stoppen |
| `rdm.discover` | – | RDM-Geräte suchen (Fortschritt: `status.rdm.busy`) |
| `rdm.list` | – | Antwort `devices`: `i`, `uid`, `addr`, `footprint`, `label`, `model`, `manufacturer`, `identify` |
| `rdm.identify` | `i`, `on` (true/false) | Gerät blinken lassen |
| `rdm.address` | `i`, `addr` (1…512) | DMX-Startadresse setzen |
| `ping.start` | `to`: `gw`/`dns`/`switch`/`internet` **oder** `ip` | Dauer-Ping (Ergebnis in `status.ping`) |
| `ping.stop` | – | Ping stoppen |
| `update.check` | – | nach neuer Firmware suchen |
| `update.install` | – | gefundene Firmware installieren (signiert, Bluetooth geht dabei aus) |
| `wifi.set` | `ssid`, `pass` (leer oder mind. 8 Zeichen) | WLAN-Zugang speichern |

Beispiele:

```
{"cmd":"dmx.set","ch":1,"vals":[255,128,0],"id":1}
{"cmd":"send.start","target":"both","proto":"sacn","universe":1,"id":2}
{"cmd":"rdm.address","i":0,"addr":101,"id":3}
```

## Ausprobieren am PC

`tools/ble-test.py` (Python, Paket `bleak`) verbindet sich, zeigt den Status und schickt
Befehle aus der Kommandozeile:

```
pip install bleak
python tools/ble-test.py                       # Status anzeigen
python tools/ble-test.py '{"cmd":"rdm.list"}'  # Befehl schicken, Antwort zeigen
```

Am Handy eignen sich zum Testen Apps wie *nRF Connect* (Android/iOS): verbinden, Code
eingeben, bei *status* und *reply* Notifications einschalten, auf *cmd* Text schreiben.
