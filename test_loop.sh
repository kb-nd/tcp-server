#!/usr/bin/env bash
# ===========================================================================
#  test_loop.sh  —  Több iterációs teszt a tcp-serverhez
# ---------------------------------------------------------------------------
#  Használat:
#    ./test_loop.sh [iterációk] [host] [port]
#    TLS=1 ./test_loop.sh [iterációk] [host] [port]
#
#  Példák:
#    ./test_loop.sh 10                      # 10 ciklus plain TCP-n
#    TLS=1 ./test_loop.sh 5 127.0.0.1 8443  # 5 ciklus TLS-en
# ===========================================================================
set -uo pipefail

ITER="${1:-5}"
HOST="${2:-127.0.0.1}"
PORT="${3:-8080}"
PASS=0
FAIL=0

send() {
    if [ "${TLS:-0}" = "1" ]; then
        printf '%s\nQUIT\n' "$1" | openssl s_client -connect "$HOST:$PORT" -quiet 2>/dev/null
    else
        printf '%s\n' "$1" | nc -q1 "$HOST" "$PORT" 2>/dev/null
    fi
}

check() {
    local reply="$1"
    local expect="$2"
    if echo "$reply" | grep -q "$expect"; then
        echo "  ✓"
        ((PASS++))
    else
        echo "  ✗ (várt: $expect, kapott: $reply)"
        ((FAIL++))
    fi
}

log() {
    local name="$1"
    echo "[$i/$ITER]  $name"
}

PROTO="plain TCP"
[ "${TLS:-0}" = "1" ] && PROTO="TLS"

# Indítás előtt gyors ellenőrzés
if ! send "PING" | grep -q "OK PONG"; then
    echo "HIBA: a szerver nem elérhető $HOST:$PORT ($PROTO)"
    exit 1
fi

echo "========================================================"
echo " Teszt indítása: $ITER ciklus, $HOST:$PORT ($PROTO)"
echo " Dátum: $(date)"
echo "========================================================"
echo

START=$(date +%s%N)

for i in $(seq 1 "$ITER"); do

    TS=$(date +%s%N)

    # --- REGISTER ---
    log "REGISTER"
    R=$(send "REGISTER user${i} user${i}@x.com user pass${i}")
    check "$R" "OK id="

    # --- LOGIN (helyes) ---
    log "LOGIN"
    R=$(send "LOGIN user${i}@x.com pass${i}")
    check "$R" "OK id="

    # --- LOGIN (hibás) ---
    log "LOGIN (rossz jelszó)"
    R=$(send "LOGIN user${i}@x.com wrongpass")
    check "$R" "ERR"

    # --- GET ---
    log "GET"
    id=$(echo "$R" | grep -oP 'id=\K\d+')
    if [ -z "$id" ]; then
        id=$(echo "$(send "LIST")" | grep "user${i}" | grep -oP 'id=\K\d+' | head -1)
    fi
    if [ -n "$id" ]; then
        R=$(send "GET $id")
        check "$R" "OK id=${id}"
    else
        echo "  ⚠ id lekérés sikertelen"
    fi

    # --- LIST ---
    log "LIST"
    R=$(send "LIST")
    check "$R" "OK count="

    # --- UPDATE ---
    log "UPDATE"
    if [ -n "$id" ]; then
        R=$(send "UPDATE $id user${i}_uj - - newpass${i}")
        check "$R" "OK"
    fi

    # --- DELETE ---
    log "DELETE"
    if [ -n "$id" ]; then
        R=$(send "DELETE $id")
        check "$R" "OK"
    fi

    # --- PING ---
    log "PING"
    R=$(send "PING")
    check "$R" "OK PONG"

    T=$(( ($(date +%s%N) - TS) / 1000000 ))
    echo "  ⏱ ${T}ms"
    echo

done

END=$(date +%s%N)
TOTAL_MS=$(( (END - START) / 1000000 ))
AVG=$(( TOTAL_MS / ITER ))

echo "========================================================"
echo " Eredmények"
echo "========================================================"
echo " Ciklusok:  $ITER"
echo " Sikeres:   $PASS"
echo " Sikertelen: $FAIL"
echo " Teljes idő: ${TOTAL_MS}ms"
echo " Átlag/ciklus: ${AVG}ms"
echo "========================================================"

exit $FAIL
