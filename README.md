# Sharkie

Handlicher Tester für **DMX (XLR 5-pol)** und **Ethernet**: DMX empfangen und senden,
Netzwerk-Link und DHCP prüfen. Ausbaustufe 1 läuft mit fertigen Modulen.

## Hardware (Stufe 1)

| Teil | Hinweis |
|---|---|
| Olimex **ESP32-POE-ISO** | Variante **ohne** WROVER |
| Digilent **Pmod RS485** (ADM2582E, isoliert) | an 3,3 V, ~RE und DE gebrückt |
| Seetronic MJ5F2C (Stecker) + MK5F2C (Buchse) | parallel verdrahtet |
| 2,8″ SPI-TFT (ILI9341 oder ST7789) | 320×240 |
| KY-040 Drehencoder | mit Taster |
| Olimex LiPo-Akku | an der Akkubuchse des Boards |

Gehäuse: siehe [gehaeuse/README.md](gehaeuse/README.md).

### Pinbelegung

| Funktion | GPIO |
|---|---|
| DMX TX → Pmod J2 Pin 2 (TxD) | 4 |
| DMX RX ← Pmod J2 Pin 3 (RxD) | 36 |
| DMX Richtung → Pmod J2 Pin 1 (~RE) + Pin 4 (DE) | 13 |
| Pmod J2 Pin 5 / Pin 6 | GND / 3,3 V |
| Display SCK / MOSI / DC / CS | 14 / 2 / 15 / 5 |
| Display RESET + LED | an 3,3 V |
| Touch T_CLK / T_DIN | 14 / 2 (zusammen mit SCK / MOSI vom Display) |
| Touch T_DO / T_CS | 39 / 0 |
| Touch T_IRQ | nicht anschließen |
| Encoder A / B / Taster | 32 / 33 / 16 |
| Zurück-Taste | 34 (BUT1 auf dem Board) |

Pmod-Klemmen für Halbduplex brücken: A mit Y, B mit Z (Beschriftung im Digilent-Referenzhandbuch prüfen).
XLR: Pin 1 = GND **der isolierten Seite**, Pin 2 = Data− (B/Z), Pin 3 = Data+ (A/Y).
120 Ω über einen Schalter zwischen A und B als Terminierung.

Pins stehen in `include/pins.h`, die Display-Pins in `platformio.ini`.
Bitte mit dem Schaltplan der eigenen Board-Revision abgleichen.

**Touch:** Das 2,8"-Modul mit Stift hat einen resistiven Touch (Chip XPT2046) mit eigenen
Anschlüssen `T_…`. Auf dem Olimex ist kaum noch ein Pin frei, deshalb:
- **T_DO an GPIO39.** GPIO39 war für die Netzteil-Erkennung gedacht. Die Lötbrücke dafür
  auf dem Board (PWR_SENS o. ä.) muss **offen** bleiben. Die Kopfzeile zeigt dann kein `+`
  beim Laden mehr, die Akkuanzeige selbst bleibt.
- **T_CS an GPIO0.** GPIO0 ist ein Boot-Pin. Als CS-Leitung zum Touch-Chip stört er den
  Start nicht. Er darf aber nichts anderes auf Masse ziehen.
- Die Pins `SD_…` des Moduls (SD-Karte) bleiben frei.

## Erstes Flashen ohne Programmierumgebung (Browser)

1. Im GitHub-Repo unter **Releases** die Datei `sharkie-komplett.bin` herunterladen
2. In **Chrome oder Edge** <https://espressif.github.io/esptool-js/> öffnen
3. Board per USB anschließen, **Connect** klicken, den Port wählen (meist „USB-SERIAL CH340“)
4. Bei Flash Address `0x0` eintragen, die Datei wählen, **Program** klicken
5. Danach den Reset-Knopf am Board drücken (oder USB kurz abziehen)

Erkennt Windows das Board nicht, fehlt der Treiber für den USB-Chip CH340. Er ist bei
Olimex und beim Hersteller WCH erhältlich.

## Bauen und Flashen

1. [VS Code](https://code.visualstudio.com/) + Erweiterung **PlatformIO IDE** installieren
2. Diesen Ordner öffnen
3. Board per USB anschließen, unten in der Leiste auf **→ (Upload)** klicken
4. **Serial Monitor** (Stecker-Symbol) zeigt die Log-Ausgaben mit 115200 Baud

Oder per Kommandozeile: `pio run -t upload && pio device monitor`

Wenn du ein ST7789-Display hast, ändere in `platformio.ini` die Zeile `-DILI9341_DRIVER=1`
zu `-DST7789_DRIVER=1`.

## Updates

Sharkie kann sich neue Firmware selbst holen oder per Ethernet bekommen. Jedes Update wird
in den zweiten Firmware-Platz geschrieben und geprüft. Startet die neue Version nicht sauber,
springt Sharkie automatisch auf die alte zurück.

**Wichtig:** Die neue Speicheraufteilung (2 × 1,9 MB) muss **einmal per USB** geflasht werden.
Danach geht alles über das Netz.

### Signierte Firmware

Sharkie installiert über Internet und Web-Upload **nur Firmware mit gültiger Signatur**.
Signiert ist die Firmware zusammen mit ihrer Versionsnummer (ECDSA P-256). So lässt sich
weder fremde Firmware noch eine alte Version als „neu“ unterschieben. Die Prüfung passiert,
**bevor** auf die neue Firmware umgeschaltet wird.

**Einmalig einrichten** (ist erledigt, nur für einen neuen Schlüssel nötig):

Windows (PowerShell, braucht Git für Windows), am besten außerhalb des Repo-Ordners:
```powershell
& "C:\Program Files\Git\usr\bin\openssl.exe" ecparam -name prime256v1 -genkey -noout -out sharkie-signing-key.pem
& "C:\Program Files\Git\usr\bin\openssl.exe" ec -in sharkie-signing-key.pem -pubout
Get-Content sharkie-signing-key.pem | Set-Clipboard
```
Linux/macOS/Git Bash: `bash tools/make-signing-key.sh`

1. Den **kompletten** Inhalt von `sharkie-signing-key.pem` (mit den BEGIN-/END-Zeilen) auf GitHub
   als Secret anlegen: Repo → Settings → Secrets and variables → Actions →
   **New repository secret**, Name `SHARKIE_SIGNING_KEY`
2. `sharkie-signing-key.pem` sicher aufheben (z. B. Passwort-Manager). **Nie committen.**
   Wer diese Datei hat, kann Firmware für Sharkie signieren.
3. Den öffentlichen Schlüssel (`-----BEGIN PUBLIC KEY-----` …) in `include/signing_key.h`
   eintragen und Sharkie einmal per USB flashen.

Ohne eingebauten Schlüssel zeigt Sharkie auf der Seite System „kein Schlüssel!“ und lehnt
Updates ab. Ohne Secret bricht die GitHub Action beim Release ab, statt ein unsigniertes
Release zu veröffentlichen.

Eine selbst gebaute Firmware für den Web-Upload signieren:
```
bash tools/sign-firmware.sh .pio/build/sharkie/firmware.bin 0.4.1 sharkie-signing-key.pem
```

**Entwickler-Build:** `pio run -e sharkie-dev -t upload` (per USB) erlaubt lokale Uploads
ohne Signatur, also Web-Upload und Upload direkt aus PlatformIO, aber weiterhin nur bei
Web-Freigabe am Gerät. Updates aus dem Internet brauchen auch dort immer eine Signatur.
Die Release-Builds der GitHub Action sind nie Entwickler-Builds.

### 1. Aus dem Internet (GitHub-Releases)
- Sharkie sucht 30 s nach dem Start und dann alle 12 h nach einer neuen Version,
  oder auf der Seite **System** mit „Nach Update suchen“.
- Weg ins Internet: zuerst Ethernet, sonst das gespeicherte **WLAN** (z. B. Handy-Hotspot).
- Installiert wird **nur nach Bestätigung** („Update installieren“), und nicht,
  solange gesendet wird oder eine Bridge läuft.
- Funktioniert erst, wenn das Repo öffentlich ist. Vorher zeigt Sharkie „kein Release“.

### 2. Ohne Internet, per Laptop am Kabel
1. Am Gerät: **System → Web-Freigabe (10 min)**
2. Im Browser die IP von Sharkie öffnen (steht auf der Status-Seite)
3. `firmware.sig` und `firmware.bin` auswählen und hochladen (beide hängen am Release)

Oder direkt aus PlatformIO (nur Entwickler-Build, ebenfalls nur bei aktiver Web-Freigabe):
```
pio run -e sharkie-ota -t upload --upload-port <IP von Sharkie>
```

### WLAN einrichten
**Am Gerät (Bildschirmtastatur):**
1. **System → WLAN einrichten**. Sharkie sucht die Netze in der Nähe (stärkstes oben, ||||
   = Signal, „offen“ = ohne Passwort).
2. Netz antippen (oder mit dem Knopf wählen und drücken), Passwort auf der Tastatur eingeben, OK.
   Für ein verstecktes Netz: „Anderes Netz: Name eingeben“.
3. Sharkie speichert und testet sofort: „Verbunden: IP“ in Grün, sonst „Passwort falsch?“.

Tastatur: „Aa“ = ein Großbuchstabe (zweimal = Feststelltaste, Orange), „#+=“ = Sonderzeichen,
„<-“ = Zeichen löschen, „Abbr.“ / BUT1 / lang drücken = abbrechen. Mit dem Drehknopf:
drehen wählt die Taste (gelber Rahmen), drücken gibt sie ein. Umlaute gibt es nicht.

**Mit dem Handy (Hotspot):** in derselben Liste „Mit dem Handy einrichten (Hotspot)“. Sharkie
öffnet ein eigenes WLAN `Sharkie-XXXX`, Name und Passwort stehen auf dem Display. Mit dem Handy
verbinden, die Einrichtungsseite öffnet sich (sonst `http://192.168.4.1`), Name und Passwort
eintragen und speichern.

WLAN wird nur für Update-Prüfungen kurz eingeschaltet. Art-Net und sACN laufen immer über Ethernet.

### Neues Release veröffentlichen
```
git tag v0.6.1
git push origin v0.6.1
```
Oder auf github.com: **Releases → Draft a new release**, bei „Choose a tag“ z. B. `v0.6.1`
eintippen und „Create new tag“ wählen, dann **Publish release**.
Die GitHub Action baut die Firmware mit dieser Versionsnummer, signiert sie und hängt
`firmware.bin`, `firmware.sig`, `version.txt` und `sharkie-komplett.bin` an das Release.

## Bedienung

| Aktion | Wirkung |
|---|---|
| Hauptmenü | Nach dem Start: alle Seiten untereinander, **System** ganz unten |
| Drehen | im Menü: Punkt wählen. Auf einer Seite: Zeile/Wert ändern |
| Drücken | im Menü: Seite öffnen, Seiten mit Bedienung sind sofort bedienbar. Auf einer Seite: ausführen |
| Lang drücken | **zurück** (wie BUT1), auf jeder Seite |
| BUT1 | zurück ins Menü (aus Unterpunkten erst eine Ebene zurück) / Senden stoppen |

Mit Touch (vorher einmal **System → Touch kalibrieren**):

| Geste | Wirkung |
|---|---|
| Menüpunkt antippen | Seite öffnen |
| Nach oben / unten ziehen | Menü und RDM-Liste scrollen (die Liste folgt dem Finger, ausgewählt wird erst beim Antippen). In den DMX-/Art-Net-/sACN-Monitoren: Kanalseiten blättern |
| Antippen | wie Drücken. In Listen die Zeile direkt antippen, ein Tipp genügt |
| Halten | wie lang drücken |
| Ziehen nach rechts / links (beim Bearbeiten) | wie Drehen, z. B. Kanal oder Wert ändern |
| Kopfzeile antippen | zurück (wie BUT1) |

Ohne Kalibrierung ist Touch aus. So entstehen keine Geistereingaben, wenn kein Touch angeschlossen ist.
Die Kalibrierung bleibt gespeichert, auch nach Updates. Nach dem vierten Kreuz zeigt Sharkie
„Touch kalibriert“ und kehrt zur System-Seite zurück. Steht „Nicht plausibel“ da, wurde eine Ecke
doppelt erkannt: einfach nochmal die vier Kreuze antippen.

Zählt der Encoder nur jede zweite Rastung, ist es ein Typ mit zwei Flanken pro Rastung:
in `platformio.ini` bei `build_flags` die Zeile `-DENC_HALF_STEP=1` ergänzen.

Sharkie startet immer im **Empfangsmodus**. So wird nie versehentlich in eine laufende Anlage gesendet.

### Seiten

| Seite | Inhalt |
|---|---|
| **Status** | Link, IP, Switch/Port, VLAN, DMX, Art-Net, aktive Route |
| **Netzwerk** | Speed/Duplex, MAC, IP mit Herkunft (DHCP / APIPA / fest), Maske, Gateway, DNS, Link-Wechsel (Wackelkontakt-Indikator) |
| **Ping** | Dauer-Ping auf Gateway, DNS lokal (vom DHCP), Switch (aus LLDP/CDP), DNS 1.1.1.1 (Cloudflare, prüft den Weg ins Internet) oder eine eigene IP. Zeigt Antwortzeit, Verlust, min/avg/max. Drücken, Ziel wählen, Drücken = Start/Stopp. Bei „Eigene IP“ Oktett für Oktett eindrehen |
| **Switch (LLDP/CDP)** | Switch-Name, Port, Port-Beschreibung, VLAN, Mgmt-IP, PoE, Modell |
| **DMX Monitor** | XLR-Eingang: fps, Kanäle, Start-Code, Fehler, 32 Kanäle pro Seite (Drehen = blättern) |
| **DMX Timing** | Break- und MAB-Länge des eingehenden Signals (aktuell, min, max) mit Prüfung gegen die Norm (Break ≥ 88 µs, MAB ≥ 8 µs), fps, Fehler. Drücken = Min/Max zurücksetzen |
| **Art-Net Monitor** | empfangene Universes mit Quelle und fps, warnt bei **zwei Quellen auf einem Universe**. Drehen = blättern, Drücken = nächstes Universe |
| **sACN Monitor** | empfangene sACN-Universes mit Quellenname, Priorität und fps, warnt bei mehreren Quellen. Bedienung wie Art-Net Monitor |
| **Art-Net Nodes** | per ArtPoll gefundene Geräte. Drücken = neu suchen |
| **RDM** | Geräte an der DMX-Linie suchen: Startadresse, Name, Hersteller, Modell, Kanalzahl, Modus. Gerät auswählen → Identify an/aus, Startadresse setzen. Lang drücken (in der Seitenansicht) = neu suchen |
| **Senden** | Werte von Hand senden. Drehen (vor dem Start) = Ziel wechseln: XLR / Netz / beides. Netz = das auf „Bridge“ gewählte Protokoll. Drücken = Start, dann Drehen = Kanal, Drücken = Wert, BUT1 lang = alles 0, BUT1 oder lang drücken = Stopp |
| **Bridge** | Netz → DMX oder DMX → Netz, Protokoll Art-Net oder sACN. Universe einstellen, starten. Läuft im Hintergrund weiter, gestoppt wird über „Aktion“ |
| **System** | Version, Update-Status, Akku. Darunter: Update suchen/installieren, Web-Freigabe, WLAN einrichten, Netzwerk-Adresse, Touch kalibrieren, Bluetooth (App), Ausschalten |

### Netzwerk-Adresse: DHCP, APIPA, feste IP

- **Automatisch (Standard):** Sharkie fragt per DHCP nach einer Adresse. Kommt nach
  10 Sekunden keine, nimmt es wie ein Windows-PC eine **APIPA-Adresse 169.254.x.y**
  (Maske 255.255.0.0). Vorher prüft es per ARP, dass die Adresse frei ist. Damit klappt
  Art-Net/sACN auch direkt am Pult oder Node ohne DHCP-Server, wenn die Gegenseite ebenfalls
  APIPA nutzt. Status und Netzwerk zeigen dann „(APIPA)“ in Orange. Im Hintergrund fragt
  Sharkie alle 30 s nach einem DHCP-Server und wechselt sofort, wenn einer antwortet.
  Bei jedem neuen Link wird wieder zuerst DHCP versucht.
- **Fest:** **System → Netzwerk-Adresse** öffnen, „Adresse“ auf *fest* stellen, IP, Maske,
  Gateway und DNS einstellen, dann „Speichern und anwenden“. Zeile **antippen** öffnet einen
  Ziffernblock (Adresse eintippen, OK). Mit dem **Drehknopf** wird Zahl für Zahl eingedreht
  (Drücken = nächste Zahl). Gateway und DNS dürfen 0.0.0.0 bleiben, wenn es keine gibt. Lang drücken oder
  BUT1 = abbrechen ohne Speichern. Die Einstellung bleibt gespeichert, auch nach Updates.
  Zurück auf automatisch: dort „Adresse“ wieder umstellen und speichern.

### Bluetooth (für eine Handy-App)

**System → Bluetooth (App)** schaltet Bluetooth Low Energy ein. Sharkie heißt dann
`Sharkie-XXXX`. Beim ersten Verbinden zeigt das Display einen 6-stelligen Code, der am
Handy eingegeben wird. Danach kann die App Status, Netzwerk, Switch-Port und DMX-Werte
lesen sowie senden, Bridge, RDM, Ping, Updates und WLAN steuern. Nach einem Neustart ist
Bluetooth wieder aus. Das Protokoll für App-Entwickler steht in [docs/ble.md](docs/ble.md),
zum Ausprobieren am PC gibt es `tools/ble-test.py`.

### Ein/Aus-Taster (optional)

Das Olimex-Board hat keinen Schalter: Mit Akku läuft es, bis der Akku leer ist.
Mit einem **Pololu Mini Pushbutton Power Switch LV (#2808)** zwischen Akku und Board
schaltet ein Taster Sharkie ein und aus, und Sharkie kann sich selbst abschalten:
über **System → Ausschalten** (zweimal drücken) und automatisch bei leerem Akku
(zweimal hintereinander unter 3,30 V, also nach etwa 1 Minute).

Teile: Pololu #2808, Schottky-Diode 1N5819 (oder SS14), 2 × Widerstand 10 kΩ,
ein Taster (schließt beim Drücken) fürs Gehäuse, Akku-Zwischenkabel.

| Von | Nach |
|---|---|
| Akku + | Modul **VIN** |
| Modul **VOUT** | Akkubuchse + am Board |
| Akku − | Akkubuchse − am Board **und** Modul **GND** |
| Diode 1N5819: Anode (ohne Ring) | Modul **VOUT** |
| Diode 1N5819: Kathode (mit Ring) | Modul **VIN** |
| Taster | Modul **A** und **B** |
| GPIO3 (U0RXD) am Board | 10 kΩ → Modul **OFF** |
| Modul **OFF** | 10 kΩ → GND |

Wichtig:
- **Die Diode ist Pflicht.** Das Modul leitet nur vom Akku zum Board. Ohne Diode kann
  das Board den Akku nicht laden. Mit Diode lädt der Akku immer, wenn PoE oder USB
  dran ist, auch wenn Sharkie aus ist. Wegen der Diode wird er nur auf etwa 4,0 V
  geladen (rund 85–90 %). Das schont den Akku.
- **GPIO3** ist der einzige freie Pin, er ist auch die Empfangsleitung zum Flashen per USB.
  Der 10-k-Teiler sorgt dafür, dass das Flashen weiter geht und das Modul beim Start
  nicht abschaltet. Die serielle Konsole kann dann nur noch senden, nicht empfangen.
  Den Pin vor dem Löten am Board-Aufdruck (GPIO3 / U0RXD / RXD) prüfen.
- Ohne Modul: in `include/pins.h` `PIN_POWER_OFF` auf `-1` setzen.
- Hängt Sharkie an PoE oder USB, trennt „Ausschalten“ nur den Akku. Sharkie läuft
  weiter und zeigt das an.
- Die Akkuleitungen nie gleichzeitig abisolieren, Polarität vor dem Einstecken messen.

### Hinweise

- **RDM:** Sharkie muss der einzige Sender auf der Linie sein. Weil XLR-Ein- und Ausgang
  parallel verdrahtet sind, vorher das Pult abziehen. Während einer RDM-Abfrage stoppt
  Sharkie jedes Senden und jede Bridge.
- **Akku-Anzeige** oben rechts in der Kopfzeile.
  Laut Olimex misst das Board die Akkuspannung an GPIO35 (Teiler 1:2). Bei manchen
  Revisionen muss dafür eine Lötbrücke geschlossen werden (Schaltplan der eigenen Revision
  prüfen). Die Erkennung der externen Versorgung an GPIO39 ist aus, weil dort der Touch hängt. Zeigt die Seite System „nicht erkannt“, ist die
  Messung nicht verbunden. Werte in `include/pins.h` anpassen.
- Gemessen wird nur alle 30 s: Beim ESP32 stört jeder Zugriff auf den Analog-Wandler kurz
  den Pin GPIO36, an dem der DMX-Empfang hängt (Errata 3.11). Ein einzelner Fehler im
  DMX-Fehlerzähler alle 30 s kann daher von der Akkumessung kommen.

- **LLDP/CDP** kommt nur von Managed Switches, typischerweise alle 30 s. Wenn nie etwas ankommt,
  in `platformio.ini` die Zeile `-DLLDP_PROMISCUOUS=1` einkommentieren.
- **Art-Net-Universes** zählen ab 0, angezeigt als `Nummer (Net:SubNet:Universe)`.
  Manche Pulte zählen in ihrer Oberfläche ab 1, dann ist „Universe 1“ am Pult hier die 0.
- Sharkie sendet Art-Net als Broadcast ins eigene Subnetz und antwortet auf ArtPoll,
  erscheint also in der Node-Liste von Pulten.
- **Bridge Netz → DMX** hält bei Signalverlust den letzten Stand („hold last look“).
- **sACN-Universes** zählen ab 1. sACN läuft per Multicast: Sharkie hört auf Universe 1–4,
  auf das auf „Bridge“ eingestellte und auf alle, die Quellen per Universe-Discovery melden.
  Wegen eines Limits im Netzwerk-Stack sind das höchstens 5 Universes gleichzeitig;
  ein neu eingestelltes Bridge-Universe verdrängt dann das älteste.
- Bei sACN gewinnt die Quelle mit der **höchsten Priorität**. Bei gleicher Priorität
  zeigt Sharkie eine Warnung und folgt der zuerst gesehenen Quelle (kein HTP-Merge).
- Beim Stoppen sendet Sharkie über sACN ein „Stream Terminated“, damit Empfänger sofort umschalten.

## Simulator (PC und Handy)

Jedes Release hat die Datei **`sharkie-simulator.html`**. Herunterladen, im Browser
öffnen – fertig, ohne Installation und ohne Internet. Darin läuft der echte
Bildschirm-Code (`src/ui/Ui.cpp`, `Touch.cpp`, `Settings.cpp`), übersetzt nach
WebAssembly. Netz, DMX, Art-Net, sACN, LLDP, RDM, Akku und Updates sind nachgespielt
und lassen sich unter dem Gerät an- und ausschalten (Kabel ziehen, Konflikt, Akku leer …).

- Drehknopf: drehen (Maus ziehen, Mausrad, ◀ ▶ oder Pfeiltasten), drücken (Klick/Enter),
  lang drücken (halten).
- BUT1: Esc, halten = lang.
- Touch: direkt aufs Display tippen, halten, wischen.
- Einstellungen (feste IP, Touch-Kalibrierung …) bleiben im Browser gespeichert.

**Alle Versionen auf einer Seite:** einmalig im Repo *Settings → Pages → Source:
GitHub Actions* einstellen. Danach legt jedes Release den Simulator zusätzlich unter
`https://mrpancaketwtch.github.io/Sharkie/` ab (Liste aller Versionen). Manuell neu
erzeugen: *Actions → Firmware → Run workflow*.

Selbst bauen (Emscripten nötig, TFT_eSPI kommt aus `pio run`):

```
source ~/emsdk/emsdk_env.sh
sim/build.sh            # -> sim/build/sharkie-simulator.html
```

## Aufbau des Codes

```
include/pins.h       Pinbelegung
include/config.h     Name, Version, Zeitwerte
src/main.cpp         Hauptschleife
src/Router.*         wer sendet wohin (manuell, Bridge)
src/net/Network.*    Ethernet, Link, DHCP / APIPA / feste IP
src/net/Lldp.*       LLDP/CDP mitlesen
src/net/ArtNet.*     Art-Net senden/empfangen, ArtPoll
src/net/Sacn.*       sACN/E1.31 senden/empfangen, Universe-Discovery
src/net/NetUniverse.h  gemeinsame Daten für Art-Net- und sACN-Universes
src/dmx/DmxPort.*    DMX senden/empfangen, Break/MAB messen (Bibliothek esp_dmx)
src/dmx/Rdm.*        RDM-Controller: suchen, Identify, Startadresse
src/net/Ping.*       Dauer-Ping
src/sys/Power.*      Akku und externe Versorgung
src/ui/Input.*       Drehencoder und Tasten
src/ui/Touch.*       Touch: Gesten und Kalibrierung
src/ui/Keyboard.*    Bildschirmtastatur (Ziffernblock, QWERTZ)
src/ui/Ui.*          Bildschirmseiten
src/sys/Updater.*    Updates aus GitHub-Releases (Ethernet oder WLAN)
src/sys/WifiTool.*   WLAN-Netze suchen, Zugangsdaten testen
src/sys/Ble.*        Bluetooth-Schnittstelle für eine App (docs/ble.md)
src/sys/WebUi.*      Weboberfläche: Upload, WLAN-Einrichtung, PlatformIO-OTA
src/sys/Settings.*   gespeicherte Einstellungen
src/sys/Signature.*  Prüfung der Firmware-Signatur
include/signing_key.h  öffentlicher Signaturschlüssel
tools/               Schlüssel erzeugen, Firmware signieren
gehaeuse/            Gehäuse (3D-Druck)
sim/                 Browser-Simulator (Ersatz für Hardware-Module)
.github/workflows/   baut Firmware, Simulator und Releases
```

## Nächste Schritte

- [x] Ping zu Gateway/Ziel
- [x] LLDP/CDP: Switch-Name, Port, VLAN
- [x] Art-Net empfangen/senden, Bridge Art-Net ↔ DMX
- [x] sACN (E1.31) empfangen/senden, Bridge
- [x] Updates über Internet (LAN/WLAN) und lokal über Ethernet
- [ ] Einstellungen (Universe, Ziel) dauerhaft speichern
- [x] Firmware signieren (nur eigene Updates zulassen)
- [x] DMX-Timing messen (Break, MAB)
- [x] RDM: Geräte finden, Adresse setzen
- [x] Akku-Anzeige
