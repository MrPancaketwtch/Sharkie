#pragma once
// Pinbelegung Sharkie auf Olimex ESP32-POE-ISO.
// Vor dem Verdrahten mit dem Schaltplan der eigenen Board-Revision abgleichen!

// ---- Ethernet (fest auf dem Board, LAN8720) ----
#define PIN_ETH_POWER   12
#define PIN_ETH_MDC     23
#define PIN_ETH_MDIO    18
#define ETH_PHY_ADDRESS 0

// ---- DMX (isoliertes RS-485-Modul, ADM2587E) ----
#define PIN_DMX_TX      4    // -> DI
#define PIN_DMX_RX      36   // <- RO (GPIO36 ist nur Eingang)
#define PIN_DMX_DE      13   // -> DE + RE gebrückt

// ---- Display (SPI) – die Pins selbst stehen in platformio.ini ----
// SCK 14, MOSI 2, DC 15, CS 5, RESET + LED an 3,3 V

// ---- Bedienung ----
#define PIN_ENC_A       32
#define PIN_ENC_B       33
#define PIN_ENC_SW      16
#define PIN_BTN_BACK    34   // Taste BUT1 auf dem Board (hat externen Pull-up)
