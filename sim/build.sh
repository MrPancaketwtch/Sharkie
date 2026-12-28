#!/usr/bin/env bash
# Baut den Sharkie-Simulator als eine einzige HTML-Datei (läuft im Browser,
# am PC und am Handy). Braucht Emscripten (em++) und die TFT_eSPI-Bibliothek
# aus PlatformIO (pio pkg install -e sharkie).
#   sim/build.sh [Ausgabedatei]   Standard: sim/build/sharkie-simulator.html
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="${1:-sim/build/sharkie-simulator.html}"
TFT="${TFT_ESPI_DIR:-.pio/libdeps/sharkie/TFT_eSPI}"
VERSION="${SHARKIE_VERSION:-$(sed -n 's/.*#define SHARKIE_VERSION "\(.*\)".*/\1/p' include/config.h)}"
[ -f "$TFT/Fonts/Font16.c" ] || { echo "TFT_eSPI nicht gefunden: $TFT (erst 'pio pkg install -e sharkie')"; exit 1; }
mkdir -p sim/build "$(dirname "$OUT")"

em++ -std=gnu++17 -O2 -Wno-unused-function \
    -Isim/include -Iinclude -Isrc -Isrc/ui -I"$TFT" \
    -DSHARKIE_VERSION="\"$VERSION\"" \
    src/ui/Ui.cpp src/ui/Touch.cpp src/ui/Keyboard.cpp src/sys/Settings.cpp \
    sim/src/Display.cpp sim/src/World.cpp sim/src/Sim.cpp \
    -sMODULARIZE=1 -sEXPORT_NAME=createSharkie -sSINGLE_FILE=1 -sENVIRONMENT=web \
    -sALLOW_MEMORY_GROWTH=1 -sEXPORTED_FUNCTIONS=_malloc,_free \
    -sEXPORTED_RUNTIME_METHODS=ccall,cwrap,UTF8ToString,HEAPU8 \
    -o sim/build/sharkie.js

python3 - "$OUT" "$VERSION" <<'PY'
import sys, datetime
out, version = sys.argv[1], sys.argv[2]
page = open("sim/web/index.html", encoding="utf-8").read()
js = open("sim/build/sharkie.js", encoding="utf-8").read()
page = page.replace("/*SHARKIE_JS*/", js).replace("{{VERSION}}", version)
open(out, "w", encoding="utf-8").write(page)
PY
echo "Simulator v$VERSION: $OUT"
