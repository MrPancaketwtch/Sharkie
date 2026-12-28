#!/usr/bin/env bash
# Sammelt sharkie-simulator.html aus allen GitHub-Releases in einen Ordner für
# GitHub Pages: <ordner>/index.html = Versionsliste, <ordner>/vX.Y.Z/ = Simulator.
# Braucht gh mit GH_TOKEN (läuft in der GitHub Action).
set -euo pipefail
SITE="${1:-site}"
mkdir -p "$SITE"
ROWS=""
LATEST=""
for TAG in $(gh release list --limit 200 --exclude-drafts --json tagName --jq '.[].tagName'); do
    if gh release download "$TAG" --pattern sharkie-simulator.html --dir "$SITE/$TAG" --clobber 2>/dev/null; then
        mv "$SITE/$TAG/sharkie-simulator.html" "$SITE/$TAG/index.html"
        DATE=$(gh release view "$TAG" --json publishedAt --jq '.publishedAt[0:10]')
        [ -z "$LATEST" ] && LATEST="$TAG"
        ROWS="$ROWS<li><a href=\"$TAG/\">$TAG</a><span>$DATE</span></li>"
    fi
done
[ -n "$LATEST" ] || { echo "Kein Release mit sharkie-simulator.html gefunden"; exit 1; }
cat > "$SITE/index.html" <<HTML
<!DOCTYPE html>
<html lang="de"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Sharkie Simulator</title>
<style>
:root{color-scheme:light dark;--sea:light-dark(#0d3b4f,#06222e);--bg:light-dark(#fff,#0c1418);--ink:light-dark(#10202a,#e6eef2);--line:light-dark(#d9e2e7,#22343d);--accent:#ff6b1a}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:17px/1.5 system-ui,sans-serif}
header{background:var(--sea);color:#eaf4f8;padding:40px max(5vw,16px)}h1{margin:0;font-size:clamp(32px,6vw,48px);line-height:1.05}
header p{color:#b9d3dd;max-width:34em}
.go{display:inline-block;margin-top:10px;padding:12px 20px;border-radius:12px;background:var(--accent);color:#1b0b00;font-weight:700;text-decoration:none}
main{padding:24px max(5vw,16px);max-width:720px}ul{list-style:none;padding:0;margin:0}
li{display:flex;justify-content:space-between;padding:12px 0;border-bottom:1px solid var(--line)}li a{color:inherit;font-weight:600}li span{color:#7d919b}
</style></head><body>
<header><h1>Sharkie Simulator</h1><p>Der Bildschirm-Code von Sharkie im Browser, am PC und am Handy. Jede Firmware-Version hat ihren eigenen Simulator.</p>
<a class="go" href="$LATEST/">Neueste Version $LATEST öffnen</a></header>
<main><h2>Alle Versionen</h2><ul>$ROWS</ul></main>
</body></html>
HTML
echo "Pages: $(ls "$SITE" | wc -l) Einträge, neueste $LATEST"
