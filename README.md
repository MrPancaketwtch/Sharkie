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

### Pinbelegung

| Funktion | GPIO |
|---|---|
| DMX TX → Pmod J2 Pin 2 (TxD) | 4 |
| DMX RX ← Pmod J2 Pin 3 (RxD) | 36 |
| DMX Richtung → Pmod J2 Pin 1 (~RE) + Pin 4 (DE) | 13 |
| Pmod J2 Pin 5 / Pin 6 | GND / 3,3 V |
| Display SCK / MOSI / DC / CS | 14 / 2 / 15 / 5 |
| Display RESET + LED | an 3,3 V |
| Encoder A / B / Taster | 32 / 33 / 16 |
| Zurück-Taste | 34 (BUT1 auf dem Board) |

Pmod-Klemmen für Halbduplex brücken: A mit Y, B mit Z (Beschriftung im Digilent-Referenzhandbuch prüfen).
XLR: Pin 1 = GND **der isolierten Seite**, Pin 2 = Data− (B/Z), Pin 3 = Data+ (A/Y).
120 Ω über einen Schalter zwischen A und B als Terminierung.

Pins stehen in `include/pins.h`, die Display-Pins in `platformio.ini`.
Bitte mit dem Schaltplan der eigenen Board-Revision abgleichen.

## Bauen und Flashen

1. [VS Code](https://code.visualstudio.com/) + Erweiterung **PlatformIO IDE** installieren
2. Diesen Ordner öffnen
3. Board per USB anschließen, unten in der Leiste auf **→ (Upload)** klicken
4. **Serial Monitor** (Stecker-Symbol) zeigt die Log-Ausgaben mit 115200 Baud

Oder per Kommandozeile: `pio run -t upload && pio device monitor`

Wenn du ein ST7789-Display hast, ändere in `platformio.ini` die Zeile `-DILI9341_DRIVER=1`
zu `-DST7789_DRIVER=1`.

## Bedienung

| Aktion | Wirkung |
|---|---|
| Drehen | Seite wechseln |
| Drücken | Seite bedienen |
| BUT1 | zurück / Senden stoppen |

Seiten:
- **Status:** Link, IP, DMX-Signal auf einen Blick
- **Netzwerk:** Speed/Duplex, MAC, IP, Maske, Gateway, DNS, Link-Wechsel (Wackelkontakt-Indikator)
- **DMX Monitor:** fps, Kanalanzahl, Start-Code, Fehler, 32 Kanäle pro Seite (Drücken, dann Drehen = blättern)
- **DMX Senden:** sendet erst nach Drücken. Drehen = Kanal wählen, Drücken = Wert ändern,
  lang drücken = alles auf 0, BUT1 = Senden stoppen

Sharkie startet immer im **Empfangsmodus**. So wird nie versehentlich in eine laufende Anlage gesendet.

## Aufbau des Codes

```
include/pins.h       Pinbelegung
include/config.h     Name, Version, Zeitwerte
src/main.cpp         Hauptschleife
src/net/Network.*    Ethernet, Link- und DHCP-Status
src/dmx/DmxPort.*    DMX senden/empfangen (Bibliothek esp_dmx)
src/ui/Input.*       Drehencoder und Tasten
src/ui/Ui.*          Bildschirmseiten
```

## Nächste Schritte

- [ ] Ping zu Gateway/Ziel
- [ ] LLDP/CDP: Switch-Name, Port, VLAN
- [ ] Art-Net / sACN empfangen und als DMX ausgeben (Bridge)
- [ ] DMX-Timing messen (Break, MAB)
- [ ] RDM: Geräte finden, Adresse setzen
- [ ] Akku-Anzeige
