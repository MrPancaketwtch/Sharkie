# Sharkie-Gehäuse (3D-Druck)

![Sharkie im Gehäuse](bilder/aussen.png)

Zwei Druckteile und ein Drehknopf, alles ohne Stützmaterial druckbar.

- **Gehäuse:** Rückwand und Seitenwände. XLR und RJ45 sitzen oben, USB unten.
- **Frontplatte:** Display-Fenster, Drehgeber und optionaler Zurück-Taster.
- **Drehknopf**

Außenmaße: **97 × 110 × 46 mm** (Breite × Höhe × Tiefe). Dazu kommen vorne der Knopf und oben die XLR-Flansche.

| Datei | Wofür |
|---|---|
| `Sharkie_Gehaeuse.FCStd` | **FreeCAD-Datei zum Bearbeiten.** Alle Maße stehen in der Tabelle „Masse“. |
| `sharkie_gehaeuse.FCMacro` | Makro, das die FreeCAD-Datei aufbaut und prüft (siehe unten) |
| `stl/Gehaeuse.stl`, `stl/Frontplatte.stl`, `stl/Drehknopf.stl` | zum Drucken, schon richtig herum gedreht |
| `Sharkie_Gehaeuse.step` | für andere CAD-Programme |
| `bilder/` | Vorschaubilder |

Erstellt und getestet mit FreeCAD 1.1. Ältere Versionen habe ich nicht getestet.

![Explosionsansicht](bilder/explosion.png)

## Vor dem Drucken: bitte nachmessen

Ein paar Maße konnte ich auf den Fotos nur schätzen. In der Tabelle „Masse“ sind sie mit **BITTE MESSEN** oder **BITTE PRÜFEN** markiert:

| Parameter | Standard | Was messen |
|---|---|---|
| `Stiftleiste_hinten` | 1 | Zeigen die Stifte der Olimex-Stiftleisten zur **Rückseite**, also wie beim Steckbrett? Dann 1: Die Platine sitzt 20 mm über dem Boden, damit die Dupont-Stecker Platz haben. Zeigen sie nach vorne: 0. |
| `RJ45_Ueberstand` | 6 | Wie weit die Netzwerkbuchse über die Platinenkante hinausragt |
| `USB_Mitte` | 14 | Mitte der USB-Buchse, gemessen von der Platinenkante mit **EXT2** (39, 36, 35 …) |
| `Glas_D` | 4,5 | Von der Oberseite der roten Display-Platine bis zur Oberfläche des Glases |
| `AA_X` | 10 | Display einschalten, J2 rechts: vom linken Platinenrand bis dahin, wo das **leuchtende Bild** anfängt |
| `Akku_D` | 10 | Dicke des Akkus. Bis 16 mm passt. Die Grundfläche darf bis 60 × 49 mm groß sein. |
| `Knopf_Flach` | 4,6 | Drehgeber-Welle mit Abflachung (D-Welle): Maß über die Abflachung. Bei einer geriffelten Welle den Wert auf `Knopf_Welle` setzen. |

**Tipp:** Druck zuerst nur die **Frontplatte**. Sie ist schnell fertig und zeigt sofort, ob Display, Drehgeber und Taster passen.

## Maße ändern in FreeCAD

1. `Sharkie_Gehaeuse.FCStd` öffnen.
2. Links im Baum doppelt auf **Masse** klicken. Die Tabelle geht auf.
3. Wert in Spalte B ändern und Enter drücken. Spalte C erklärt jeden Wert.
4. Zurück zum 3D-Reiter und **Strg+R** drücken (neu berechnen). Gehäuse, Frontplatte und Knopf passen sich an.
5. Die grauen und bunten Klötze sind nur grobe Platzhalter der Elektronik. Sie stehen in der Gruppe **Bauteile_Ansicht**. Gruppe anklicken und mit der **Leertaste** ein- und ausblenden.

Die Beschriftung (SHARKIE, LAN, DMX IN …) wandert mit, wenn sich Maße ändern. Den Text selbst änderst du im Makro in der Liste `TEXTS`.

### Prüfen und STL neu erzeugen (Makro)

1. Die geänderte Datei speichern und offen lassen.
2. **Datei → Öffnen → `sharkie_gehaeuse.FCMacro`**, dann **Makro → Makro ausführen** (Strg+F6).
3. Das Makro ändert nichts an deiner Datei. Es prüft, ob sich Gehäuse, Frontplatte und Elektronik-Platzhalter überschneiden.
4. Danach fragt es, ob es die drei STL-Dateien neu in den Ordner `stl` neben der .FCStd schreiben soll. Sie sind dann schon richtig herum für den Drucker gedreht.

Ist **keine** Sharkie-Datei aktiv, baut das Makro eine neue Datei mit den Standardmaßen.

## Drucken

- **Material:** PETG. PLA wird ab etwa 55 °C weich, und das erreicht ein Auto im Sommer schnell.
- **Einstellungen:** 0,2 mm Schichthöhe, 3 Wände, 20 % Füllung, **keine Stützen**.
- **Lage:** Die STL-Dateien liegen schon richtig, also einfach in den Slicer laden.
  - Gehäuse: Rückwand unten
  - Frontplatte: Sichtseite unten. So wird sie glatt.
  - Drehknopf: Oberseite unten
- **Gut zu wissen:** Die XLR-Löcher haben oben eine kleine Spitze (Tropfenform). Dadurch drucken sie ohne Stützen. Die Spitze verschwindet hinter dem XLR-Flansch.
- **Farbige Schrift (optional):** Die Buchstaben sind 0,6 mm tief.
  - Lass den Drucker bei **0,6 mm Höhe** das Filament wechseln (im Slicer „Farbwechsel“ oder „Pause bei Höhe“).
  - Die ersten Schichten bilden die Vorderseite, zum Beispiel schwarz. Danach geht es zum Beispiel weiß weiter, und die Schrift erscheint weiß.

## Was du zusätzlich brauchst

| Anzahl | Teil | Wofür |
|---|---|---|
| 4 | M3 × 10 Senkkopf | Frontplatte ans Gehäuse. Die Schrauben schneiden ihr Gewinde selbst. |
| 3 | M2,5 × 6 (**höchstens 6 mm lang**, sonst drückt die Spitze vorne durch) | Display an die Frontplatte |
| 2 | M2 × 6 bis 10 | Olimex auf die Abstandshalter |
| 4 + 4 | M3 × 8 bis 10 mit Mutter | XLR-Buchsen (je 2 über Kreuz) |
| 1 | Mini-Drucktaster (Schließer) für ein 7-mm-Loch, optional | Zurück-Taste vorne |
| – | doppelseitiges Schaumklebeband | Akku und Pmod festhalten |

## Zusammenbau

1. **Display:** Von hinten in die Frontplatte legen, J2 (von vorne gesehen) **rechts**. Das Glas sitzt in einer flachen Vertiefung. Mit 3 Schrauben M2,5 × 6 festschrauben. Das Loch **unten rechts bleibt frei**, denn dort läuft das Flachkabel vom Touch.
2. **Drehgeber KY-040:** Von hinten durch das Loch stecken, die Stiftleiste zeigt nach links. Scheibe und Mutter vorne aufschrauben. Neben dem Gewinde gibt es manchmal eine kleine Nase gegen Verdrehen. Die abknipsen, wenn der Drehgeber sonst nicht flach anliegt.
3. **Zurück-Taster** (optional) einsetzen. Anschluss siehe unten.
4. **XLR:** Von außen in die Oberseite setzen.
   - Links kommt der **Stecker MJ5F2C (DMX IN)**, rechts die **Buchse MK5F2C (DMX OUT)**.
   - Je 2 Schrauben über Kreuz, die Muttern innen. Es gibt 4 Löcher pro Buchse, so kannst du die Buchse auch um 180° gedreht einbauen.
5. **Olimex:** Bauteilseite nach vorne, Netzwerkbuchse oben links vor die Öffnung, USB unten. Mit 2 Schrauben M2 auf die Abstandshalter schrauben.
6. **Akku** in den Rahmen rechts, **Pmod** unten auf die Leisten. Beides mit einem Stück Schaumklebeband sichern.
7. Verkabeln wie bisher (Pinbelegung im [Haupt-README](../README.md)).
8. Frontplatte aufsetzen. Die Lippe zentriert sie. Mit 4 Senkschrauben M3 × 10 festschrauben.
9. Knopf auf die Welle drücken.

![Gehäuse offen](bilder/innen.png)

## Zurück-Taster (optional)

Der Taster wird einfach **parallel zu BUT1** angeschlossen:

- ein Bein an **GPIO34**: Stiftleiste EXT2, 4. Pin (beschriftet „34“)
- das andere Bein an **GND**

GPIO34 hat auf dem Board schon einen Pull-up-Widerstand. Die Firmware muss dafür nicht geändert werden.

Ohne Taster in der Tabelle `Taster_an` auf 0 setzen, dann verschwindet das Loch.

## Gut zu wissen

- **Bild auf dem Kopf?** Das Gehäuse ist so gebaut, dass die Display-Stiftleiste J2 rechts sitzt. Steht das Bild dann auf dem Kopf, sag Bescheid. Dann drehe ich es in der Firmware um 180°.
- **Die Front drückt nicht aufs Touch.** Zwischen Glas und Frontplatte bleiben 0,3 mm Luft (`Glas_Spalt`).
- **Die Lippe der Frontplatte hat Spiel.** Sie hat 0,3 mm Luft (`Spiel`). Wenn dein Drucker Teile zu groß oder zu klein druckt, ist das der Wert zum Nachstellen.
- **Die XLR-Maße** stammen aus dem Standard für D-Größe: Einbauloch Ø 24 mm, Schraubenabstand 19 × 24 mm. Quellen:
  - [Thomann: Seetronic MJ5F2C](https://www.thomannmusic.com/seetronic_mj5f2c_5pin_xlr.htm)
  - [Thomann: Seetronic MK5F2C](https://thomann.co.uk/seetronic_mk5f2c_5pin_xlr.htm)
  - [Seetronic-Datenblatt](https://manuals.plus/m/1b4f99a517f0bb1a7760f8610ba8da55700958f05dfa3551ad6e00457664b1b6)

![Frontplatte von innen](bilder/frontplatte_innen.png)
