#!/usr/bin/env bash
# Signierschritt der GitHub Action. Erwartet:
#   SIGNING_KEY  privater Schlüssel (PEM, aus dem Secret SHARKIE_SIGNING_KEY)
#   VERSION      Versionsnummer, z. B. 0.4.1
#   RUNNER_TEMP  temporäres Verzeichnis
# und out/firmware.bin. Schreibt out/firmware.sig.
set -euo pipefail

if [ -z "${SIGNING_KEY:-}" ]; then
    echo "::error::Secret SHARKIE_SIGNING_KEY fehlt – Release wird nicht erstellt."
    exit 1
fi

umask 077
KEYFILE="$RUNNER_TEMP/sharkie-key.pem"
trap 'shred -u "$KEYFILE" 2>/dev/null || true' EXIT
printf '%s\n' "$SIGNING_KEY" > "$KEYFILE"

# Passt der Schlüssel zum öffentlichen Schlüssel in der Firmware?
# Sonst würde kein Gerät dieses Release annehmen.
while read -r line; do
    if ! grep -qF "$line" include/signing_key.h; then
        echo "::error::include/signing_key.h passt nicht zum Secret SHARKIE_SIGNING_KEY."
        exit 1
    fi
done < <(openssl ec -in "$KEYFILE" -pubout 2>/dev/null | grep -v -- '-----')

bash tools/sign-firmware.sh out/firmware.bin "$VERSION" "$KEYFILE" out/firmware.sig
