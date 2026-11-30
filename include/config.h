#pragma once

#define SHARKIE_NAME    "Sharkie"
#define SHARKIE_VERSION "0.3.0"
#define SHARKIE_HOSTNAME "sharkie"

// Wie lange ohne DMX-Paket, bis das Signal als "weg" gilt
#define DMX_SIGNAL_TIMEOUT_MS 1000
// Display-Aktualisierung
#define UI_REFRESH_MS 100

// 1 = Ethernet im Promiscuous-Modus, falls LLDP/CDP sonst nicht ankommt
#ifndef LLDP_PROMISCUOUS
#define LLDP_PROMISCUOUS 0
#endif
