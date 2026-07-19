#!/usr/bin/env bash
# ===========================================================================
#  download_sqlite.sh
#  Letölti a hivatalos SQLite amalgamation fájlokat (sqlite3.h, sqlite3.c)
#  ebbe a mappába. Futtasd a tcp-server/ gyökérkönyvtárból:
#      bash sqlite/download_sqlite.sh
# ===========================================================================
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$HERE"

SQLITE_VERSION="3450100"   # 3.45.1
BASE="https://www.sqlite.org/2024/sqlite-amalgamation-${SQLITE_VERSION}.zip"

echo "==> Letöltés: $BASE"
if command -v curl >/dev/null 2>&1; then
    curl -fSL -o sqlite.zip "$BASE"
elif command -v wget >/dev/null 2>&1; then
    wget -O sqlite.zip "$BASE"
else
    echo "HIBA: se curl, se wget nincs telepítve." >&2
    exit 1
fi

echo "==> Kicsomagolás..."
if command -v unzip >/dev/null 2>&1; then
    unzip -o sqlite.zip
else
    python3 - <<'PY'
import zipfile, os
with zipfile.ZipFile("sqlite.zip") as z:
    z.extractall(".")
PY
fi

# A kicsomagolt mappa neve pl. sqlite-amalgamation-3450100
EXTRACTED=$(ls -d sqlite-amalgamation-* 2>/dev/null | head -n1 || true)
if [ -n "$EXTRACTED" ]; then
    cp -v "$EXTRACTED/sqlite3.h" .
    cp -v "$EXTRACTED/sqlite3.c" .
    rm -rf "$EXTRACTED"
fi

rm -f sqlite.zip

if [ -f sqlite3.h ] && [ -f sqlite3.c ]; then
    echo "==> Kész. sqlite3.h és sqlite3.c a helyén van: $HERE"
else
    echo "HIBA: a letöltés nem sikerült." >&2
    exit 1
fi
