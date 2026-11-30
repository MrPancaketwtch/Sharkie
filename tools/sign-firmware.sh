#!/usr/bin/env bash
# Signiert eine Firmware-Datei für Sharkie.
#
#   bash tools/sign-firmware.sh <firmware.bin> <version> <privater-schluessel.pem> [ausgabe.sig]
#
# Signiert wird SHA-256 über den Inhalt von firmware.bin, direkt gefolgt von der Versionsnummer.
set -euo pipefail
FW="$1"; VERSION="$2"; KEY="$3"; OUT="${4:-${FW%.bin}.sig}"

SIG=$( { cat "$FW"; printf '%s' "$VERSION"; } | openssl dgst -sha256 -sign "$KEY" | openssl base64 -A )
printf 'SHARKIE-SIG1\nversion=%s\nsig=%s\n' "$VERSION" "$SIG" > "$OUT"

# Gegenprobe mit dem öffentlichen Schlüssel
{ cat "$FW"; printf '%s' "$VERSION"; } | openssl dgst -sha256 \
    -verify <(openssl ec -in "$KEY" -pubout 2>/dev/null) \
    -signature <(printf '%s' "$SIG" | openssl base64 -d -A) >/dev/null
echo "Signiert: $OUT (Version $VERSION)"
