#!/usr/bin/env bash
# Erzeugt das Schlüsselpaar zum Signieren der Sharkie-Firmware. Einmalig ausführen.
#
#   bash tools/make-signing-key.sh
#
# Ergebnis:
#   sharkie-signing-key.pem   PRIVATER Schlüssel. Gehört NICHT ins Repo! Gut aufheben.
#   include/signing_key.h     öffentlicher Schlüssel, wird committet
set -euo pipefail
cd "$(dirname "$0")/.."

KEY=sharkie-signing-key.pem
if [ -e "$KEY" ]; then
    echo "$KEY existiert schon – nichts überschrieben." >&2
    exit 1
fi

openssl ecparam -name prime256v1 -genkey -noout -out "$KEY"
chmod 600 "$KEY" 2>/dev/null || true

{
    echo '#pragma once'
    echo '// Öffentlicher Schlüssel, mit dem Sharkie Firmware-Signaturen prüft.'
    echo '// Erzeugt von tools/make-signing-key.sh. Der private Schlüssel liegt nur beim Besitzer'
    echo '// und als GitHub-Secret SHARKIE_SIGNING_KEY.'
    echo '#define SHARKIE_SIGNING_PUBLIC_KEY \'
    openssl ec -in "$KEY" -pubout 2>/dev/null | sed 's/.*/    "&\\n" \\/'
    echo '    ""'
} > include/signing_key.h

echo
echo "Fertig."
echo " 1. Inhalt von $KEY als GitHub-Secret 'SHARKIE_SIGNING_KEY' anlegen:"
echo "    Repo -> Settings -> Secrets and variables -> Actions -> New repository secret"
echo " 2. $KEY sicher aufheben (z. B. Passwort-Manager) und NICHT committen."
echo " 3. include/signing_key.h committen und Sharkie einmal neu flashen."
