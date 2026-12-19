#pragma once
// Pinbelegung Sharkie auf Olimex ESP32-POE-ISO.
// Vor dem Verdrahten mit dem Schaltplan der eigenen Board-Revision abgleichen!

// ---- Ethernet (fest auf dem Board, LAN8720) ----
#define PIN_ETH_POWER   12
#define PIN_ETH_MDC     23
#define PIN_ETH_MDIO    18
#define ETH_PHY_ADDRESS 0

// ---- DMX (Digilent Pmod RS485, ADM2582E, isoliert) ----
#define PIN_DMX_TX      4    // -> Pmod J2 Pin 2 (TxD)
#define PIN_DMX_RX      36   // <- Pmod J2 Pin 3 (RxD), GPIO36 ist nur Eingang
#define PIN_DMX_DE      13   // -> Pmod J2 Pin 1 (~RE) + Pin 4 (DE) gebrückt

// ---- Display (SPI) – die Pins selbst stehen in platformio.ini ----
// SCK 14, MOSI 2, DC 15, CS 5, RESET + LED an 3,3 V
// Touch (XPT2046, gleicher SPI-Bus): T_CLK -> 14, T_DIN -> 2,
// T_DO -> GPIO39, T_CS -> GPIO0, T_IRQ bleibt frei.
// GPIO0 ist ein Boot-Pin; als CS-Leitung zum Touch-Chip stört er den Start nicht.

// ---- Bedienung ----
#define PIN_ENC_A       32
#define PIN_ENC_B       33
#define PIN_ENC_SW      16
// 1, falls der Encoder nur jede zweite Rastung zählt (Typ mit 2 Flanken pro Rastung)
#ifndef ENC_HALF_STEP
#define ENC_HALF_STEP   0
#endif
#define PIN_BTN_BACK    34   // Taste BUT1 auf dem Board (hat externen Pull-up)

// ---- Stromversorgung (Olimex ESP32-POE-ISO) ----
// Laut Olimex: Akkuspannung über Teiler 470k/470k an GPIO35,
// externe Versorgung an GPIO39. Je nach Revision müssen dafür Lötbrücken
// (z. B. BAT_SENS / PWR_SENS) geschlossen werden – Schaltplan prüfen.
#define PIN_BAT_SENSE   35
#define BAT_DIVIDER     2.0f
// GPIO39 ist jetzt die Touch-Datenleitung (T_DO). Die Lötbrücke für die
// Netzteil-Erkennung (PWR_SENS) auf dem Board muss deshalb OFFEN bleiben.
#define PIN_EXT_POWER   -1   // -1 = nicht vorhanden

// ---- Ein/Aus-Taster (Pololu Mini Pushbutton Power Switch LV, #2808) ----
// Das Modul sitzt zwischen Akku und Akkubuchse. Sharkie schaltet sich selbst
// ab, indem es einen kurzen High-Puls auf OFF gibt. Alle anderen GPIOs sind
// belegt, darum GPIO3 (UART-Empfang, wird nur zum Flashen per USB gebraucht):
//   GPIO3 --10k-- OFF,  OFF --10k-- GND
// Der Spannungsteiler hält OFF beim Start sicher unter 1 V (interner Pull-up
// des ESP32) und lässt das Flashen per USB weiter funktionieren.
// Schottky-Diode (1N5819) parallel zum Modul: Anode an VOUT (Board),
// Kathode an VIN (Akku) – sonst kann das Board den Akku nicht laden.
// -1 = kein Modul eingebaut.
#define PIN_POWER_OFF   3
