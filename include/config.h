#pragma once

#define SHARKIE_NAME    "Sharkie"
// Die Version setzt beim Release die GitHub Action aus dem Git-Tag (v0.4.0 -> "0.4.0")
#ifndef SHARKIE_VERSION
#define SHARKIE_VERSION "0.6.1"
#endif
#define SHARKIE_HOSTNAME "sharkie"

// Wie lange ohne DMX-Paket, bis das Signal als "weg" gilt
#define DMX_SIGNAL_TIMEOUT_MS 1000
// Display-Aktualisierung
#define UI_REFRESH_MS 100

// 1 = Ethernet im Promiscuous-Modus, falls LLDP/CDP sonst nicht ankommt
#ifndef LLDP_PROMISCUOUS
#define LLDP_PROMISCUOUS 0
#endif

// Hier sucht Sharkie nach Updates: version.txt und firmware.bin des neuesten Releases.
// Funktioniert erst, wenn das Repo öffentlich ist.
#define SHARKIE_RELEASE_URL "https://github.com/MrPancaketwtch/Sharkie/releases/latest/download"

// 1 = Entwickler-Build: Web-Upload ohne Signatur und Upload aus PlatformIO erlaubt
// (nur bei Web-Freigabe am Gerät). Release-Builds aus der GitHub Action: 0.
#ifndef SHARKIE_ALLOW_UNSIGNED_LOCAL
#define SHARKIE_ALLOW_UNSIGNED_LOCAL 0
#endif
