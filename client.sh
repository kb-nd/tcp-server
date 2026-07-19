#!/usr/bin/env bash
# ===========================================================================
#  client.sh  —  Példa kliens a tcp-serverhez (WSL/Debian, nc szükséges)
# ---------------------------------------------------------------------------
#  Hasznalat:
#    ./client.sh                         -> demó: vegigmegy az osszes muveleten
#    ./client.sh "REGISTER Alice a@x.com admin pw"   -> egyetlen parancs kuldes
#    HOST=127.0.0.1 PORT=9000 ./client.sh "PING"      -> egyedi host/port
#
#  Az 'nc' (netcat) szukseges hozza:  sudo apt install netcat-openbsd
# ===========================================================================
set -uo pipefail

HOST="${HOST:-127.0.0.1}"
PORT="${PORT:-8080}"

# Egy parancs kuldesa a szervernek, valasz kiirasa.
send() {
    local cmd="$1"
    # -q1: 1 masodperccel a bemenet vege utan zarjuk a kapcsolatot (OpenBSD nc)
    printf '%s\n' "$cmd" | nc -q1 "$HOST" "$PORT"
}

if [ "$#" -ge 1 ]; then
    # Egyetlen parancs (az osszes argumentum egy sorban)
    send "$*"
    exit 0
fi

# --- DEMO: vegigmegyunk az osszes muveleten --------------------------------
echo "=================================================="
echo " Demo: tcp-server hivasok ($HOST:$PORT)"
echo "=================================================="

echo ">>> REGISTER (uj felhasznalo)"
send "REGISTER Alice alice@x.com admin secret123"
echo

echo ">>> REGISTER (masodik felhasznalo)"
send "REGISTER Bob bob@x.com user pass456"
echo

echo ">>> LOGIN (helyes jelszo)"
send "LOGIN alice@x.com secret123"
echo

echo ">>> LOGIN (hibas jelszo -> ERR)"
send "LOGIN alice@x.com rossz"
echo

echo ">>> GET 1 (lekérés id alapján)"
send "GET 1"
echo

echo ">>> LIST (osszes felhasznalo)"
send "LIST"
echo

echo ">>> UPDATE 1 (csak nev + jelszo valtozik, email/role marad: '-')"
send "UPDATE 1 Alice2 - - newpass"
echo

echo ">>> GET 1 (ellenorzes)"
send "GET 1"
echo

echo ">>> DELETE 2 (torles)"
send "DELETE 2"
echo

echo ">>> LIST (mar csak 1 felhasznalo)"
send "LIST"
echo

echo ">>> PING (eleletjel)"
send "PING"
echo

echo ">>> ISMERETLEN parancs -> ERR"
send "FOObar"
echo

echo ">>> QUIT (kilepes)"
send "QUIT"
echo
