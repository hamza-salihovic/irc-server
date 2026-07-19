#!/bin/bash
# test_ping_pong.sh — Measure PING/PONG latency against an ft_irc server
#
# Usage:  ./test_ping_pong.sh [host] [port] [password] [num_pings]
# Default: 127.0.0.1 6667 password 10
#
# Tests sequential PINGs (measured in ms) and a rapid burst test.
# Exits non-zero if any PONG is missing.

set -uo pipefail

HOST="${1:-127.0.0.1}"
PORT="${2:-6667}"
PASS="${3:-password}"
NUM_PINGS="${4:-10}"
TIMEOUT=5

# ── colors ────────────────────────────────────────────────────────────
RED='\033[0;31m'
GRN='\033[0;32m'
BLD='\033[1m'
RST='\033[0m'
pass() { echo -e "${GRN}  PASS${RST} $*" ; }
fail() { echo -e "${RED}  FAIL${RST} $*" ; }
hdr()  { echo -e "${BLD}$*${RST}" ; }

# ── ms timestamp helper ──────────────────────────────────────────────
_start=$(date +%s%N)
ms() { awk -v s="$_start" -v n="$(date +%s%N)" 'BEGIN { printf "%d", (n - s) / 1000000 }' ; }

# ── connect via coproc (bidirectional pipe to nc) ─────────────────────
coproc NC { nc -w "$TIMEOUT" "$HOST" "$PORT"; }
NC_IN=${NC[1]}    # fd to write commands to nc
NC_OUT=${NC[0]}   # fd to read server replies from nc

send() { printf '%s\r\n' "$1" >&"$NC_IN" ; }

# Read lines from server until pattern or timeout (ms)
#   $1  : regex pattern to match
#   $2  : deadline_ms (optional, default 5000)
read_until() {
    local pattern="$1" deadline="${2:-5000}" line start_ms
    start_ms=$(ms)
    while true; do
        if IFS= read -r -t 0.3 line <&"$NC_OUT"; then
            line="${line%$'\r'}"
            [[ "$line" =~ $pattern ]] && { echo "$line"; return 0; }
        fi
        [ $(( $(ms) - start_ms )) -ge "$deadline" ] && return 1
    done
}

# ── connect & register ────────────────────────────────────────────────
hdr "=== ft_irc PING/PONG Latency Test ==="
echo "Server: ${HOST}:${PORT}  Password: ${PASS}  Pings: ${NUM_PINGS}"
echo

pass "Connected"

send "PASS ${PASS}"
send "NICK testping"
send "USER testping testping localhost :Ping Pong Tester"

if welcome=$(read_until ' 001 ' 5000); then
    pass "Registration: ${welcome}"
else
    fail "Registration failed (no 001 received)"
    exit 2
fi
send "CAP END"

# ── sequential latency test ───────────────────────────────────────────
echo
hdr "Sequential PING test (${NUM_PINGS} pings, 300ms spacing):"
echo

total=0 min=999999 max=0 failed=0 count=0

for i in $(seq 1 "$NUM_PINGS"); do
    send "PING srv${i}"
    t0=$(ms)

    # server replies: :ft_irc.42 PONG ft_irc.42 :srv<i>
    if read_until "PONG.*:srv${i}" 5000 >/dev/null; then
        lat=$(( $(ms) - t0 ))
        count=$(( count + 1 ))
        total=$(( total + lat ))
        [ "$lat" -lt "$min" ] && min="$lat"
        [ "$lat" -gt "$max" ] && max="$lat"
        printf "  PING %2d  ->  %4d ms  ok\n" "$i" "$lat"
    else
        failed=$(( failed + 1 ))
        printf "  PING %2d  ->  TIMEOUT  FAIL\n" "$i"
    fi
    sleep 0.3
done

# ── burst test ────────────────────────────────────────────────────────
echo
hdr "Burst test (5 back-to-back PINGs):"
echo

burst_t=$(ms)
for j in $(seq 1 5); do
    send "PING burst${j}"
done

burst_got=0
burst_until=$(( $(ms) + 5000 ))
while [ "$burst_got" -lt 5 ] && [ "$(ms)" -lt "$burst_until" ]; do
    if IFS= read -r -t 1 line <&"$NC_OUT"; then
        line="${line%$'\r'}"
        if [[ "$line" =~ PONG.*:burst([1-9]) ]]; then
            n="${BASH_REMATCH[1]}"
            burst_got=$(( burst_got + 1 ))
            printf "  burst PONG %d  +%-4d ms\n" "$n" "$(( $(ms) - burst_t ))"
        fi
    fi
done

failed=$(( failed + (5 - burst_got) ))

# ── summary ──────────────────────────────────────────────────────────
echo
hdr "=== Summary ==="
echo

if [ "$count" -gt 0 ]; then
    avg=$(( total / count ))
    printf "  Sequential: %d/%d ok | min %-4d ms | max %-4d ms | avg %-4d ms\n" \
        "$count" "$NUM_PINGS" "$min" "$max" "$avg"
fi
printf "  Burst:      %d/5 ok\n" "$burst_got"
echo

if [ "$failed" -eq 0 ]; then
    pass "All PONGs received — server is responsive"
    exit 0
else
    fail "$failed PONG(s) missing"
    fail "Server may be slow or unresponsive"
    exit 3
fi