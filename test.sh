#!/bin/bash

# ft_ping test suite
# Run as: sudo bash test.sh

PING="./ft_ping"
REF="/usr/bin/ping"
TMP="/tmp/ft_ping_test"
PASS=0
FAIL=0
SKIP=0

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[0;33m'
NC='\033[0m'

pass() { ((PASS++)); echo -e "  ${GREEN}PASS${NC} $1"; }
fail() { ((FAIL++)); echo -e "  ${RED}FAIL${NC} $1"; echo -e "    expected: $2"; echo -e "    got:      $3"; }
skip() { ((SKIP++)); echo -e "  ${YELLOW}SKIP${NC} $1"; }

run_ping() {
    timeout -s INT "$1" $PING ${@:2} > "$TMP" 2>&1
    cat "$TMP"
}

if [ "$EUID" -ne 0 ]; then
    echo "Run as root: sudo bash test.sh"
    exit 1
fi

if [ ! -x "$PING" ]; then
    echo "Binary $PING not found. Run 'make' first."
    exit 1
fi

echo "========================================"
echo " ft_ping test suite"
echo "========================================"

# -------------------------------------------
echo ""
echo "== 1. Error handling =="

OUT=$($PING 2>&1); EXIT=$?
if [ $EXIT -eq 64 ] && echo "$OUT" | grep -q "missing host operand"; then
    pass "No arguments -> error + exit 64"
else
    fail "No arguments" "exit 64 + missing host" "exit $EXIT"
fi

OUT=$($PING nonexistent.host.invalid 2>&1); EXIT=$?
if [ $EXIT -eq 1 ] && echo "$OUT" | grep -q "unknown host"; then
    pass "Unknown host -> exit 1"
else
    fail "Unknown host" "exit 1 + unknown host" "exit $EXIT: $OUT"
fi

OUT=$($PING -z 127.0.0.1 2>&1); EXIT=$?
if [ $EXIT -eq 64 ] && echo "$OUT" | grep -q "invalid option"; then
    pass "Invalid flag -z -> error + exit 64"
else
    fail "Invalid flag -z" "exit 64 + invalid option" "exit $EXIT"
fi

OUT=$($PING "" 2>&1); EXIT=$?
if [ $EXIT -ne 0 ]; then pass "Empty string -> non-zero exit"
else fail "Empty string" "non-zero" "exit $EXIT"; fi

# -------------------------------------------
echo ""
echo "== 2. Help / Usage =="

OUT=$($PING '-?' 2>&1); EXIT=$?
if [ $EXIT -eq 0 ] && echo "$OUT" | grep -q "Usage:"; then pass "-? shows help"
else fail "-?" "exit 0 + Usage:" "exit $EXIT"; fi

OUT=$($PING --help 2>&1); EXIT=$?
if [ $EXIT -eq 0 ] && echo "$OUT" | grep -q "Usage:"; then pass "--help shows help"
else fail "--help" "exit 0 + Usage:" "exit $EXIT"; fi

OUT=$($PING --usage 2>&1); EXIT=$?
if [ $EXIT -eq 0 ] && echo "$OUT" | grep -q "Usage:"; then pass "--usage shows usage"
else fail "--usage" "exit 0 + Usage:" "exit $EXIT"; fi

# -------------------------------------------
echo ""
echo "== 3. Header format =="

OUT=$(run_ping 2 127.0.0.1); HDR=$(echo "$OUT" | head -1)
if echo "$HDR" | grep -qE "^PING 127\.0\.0\.1 \(127\.0\.0\.1\): 56 data bytes$"; then
    pass "Header: PING 127.0.0.1 (127.0.0.1): 56 data bytes"
else
    fail "Header (IP)" "$($REF -c 1 127.0.0.1 2>&1 | head -1)" "$HDR"
fi

OUT=$(run_ping 2 google.com); HDR=$(echo "$OUT" | head -1)
if echo "$HDR" | grep -qE "^PING google\.com \([0-9]+\.[0-9]+\.[0-9]+\.[0-9]+\): 56 data bytes$"; then
    pass "Header: hostname resolves to IP"
else
    fail "Header (hostname)" "PING google.com (<ip>): 56 data bytes" "$HDR"
fi

OUT=$(run_ping 2 -v 127.0.0.1); HDR=$(echo "$OUT" | head -1)
if echo "$HDR" | grep -qE "^PING 127\.0\.0\.1.*id 0x[0-9a-f]+ = [0-9]+$"; then
    pass "Header verbose: includes id"
else
    fail "Header verbose" "PING ... id 0xXXXX = N" "$HDR"
fi

# -------------------------------------------
echo ""
echo "== 4. Reply format =="

OUT=$(run_ping 2 127.0.0.1); REPLY=$(echo "$OUT" | sed -n '2p')
if echo "$REPLY" | grep -qE "^64 bytes from 127\.0\.0\.1: icmp_seq=0 ttl=[0-9]+ time=[0-9]+\.[0-9]+ ms$"; then
    pass "Reply: 64 bytes from <ip>: icmp_seq=N ttl=N time=N.NNN ms"
else
    fail "Reply format" "$($REF -c 1 127.0.0.1 2>&1 | sed -n '2p')" "$REPLY"
fi

OUT=$(run_ping 2 google.com); REPLY=$(echo "$OUT" | sed -n '2p')
if echo "$REPLY" | grep -qE "^64 bytes from [0-9]+\.[0-9]+\.[0-9]+\.[0-9]+:"; then
    pass "Reply shows IP, not hostname (no reverse DNS)"
else
    fail "No reverse DNS" "64 bytes from <ip>:" "$REPLY"
fi

# -------------------------------------------
echo ""
echo "== 5. Sequence + Timing =="

OUT=$(run_ping 3 127.0.0.1)
SEQ0=$(echo "$OUT" | grep -c "icmp_seq=0")
SEQ1=$(echo "$OUT" | grep -c "icmp_seq=1")
if [ "$SEQ0" -ge 1 ] && [ "$SEQ1" -ge 1 ]; then
    pass "Sequence numbers increment (0, 1, ...)"
else
    fail "Sequence increment" "icmp_seq=0 then 1" "$(echo "$OUT" | grep icmp_seq)"
fi

OUT=$(run_ping 4 127.0.0.1)
COUNT=$(echo "$OUT" | grep -c "icmp_seq=")
if [ "$COUNT" -ge 3 ] && [ "$COUNT" -le 4 ]; then
    pass "Timing: ~1 packet/sec ($COUNT in ~4s)"
else
    fail "Timing" "3-4 packets in ~4s" "$COUNT packets"
fi

# -------------------------------------------
echo ""
echo "== 6. Statistics =="

OUT=$(run_ping 3 127.0.0.1)

if echo "$OUT" | grep -q "ping statistics"; then pass "Statistics header present"
else fail "Statistics header" "--- <host> ping statistics ---" "not found"; fi

if echo "$OUT" | grep -qE "[0-9]+ packets transmitted, [0-9]+ packets received, [0-9]+% packet loss"; then
    pass "Packets transmitted/received/loss"
else fail "Packets line" "N transmitted, N received, N% loss" "not found"; fi

if echo "$OUT" | grep -qE "round-trip min/avg/max/stddev = [0-9]+\.[0-9]+/[0-9]+\.[0-9]+/[0-9]+\.[0-9]+/[0-9]+\.[0-9]+ ms"; then
    pass "Round-trip min/avg/max/stddev"
else fail "Round-trip line" "min/avg/max/stddev = .../.../.../... ms" "not found"; fi

# -------------------------------------------
echo ""
echo "== 7. FQDN =="

OUT=$(run_ping 2 www.google.com.); HDR=$(echo "$OUT" | head -1)
if echo "$HDR" | grep -qE "^PING www\.google\.com\. \([0-9]+\.[0-9]+"; then
    pass "FQDN with trailing dot resolves"
else
    fail "FQDN trailing dot" "PING www.google.com. (<ip>)" "$HDR"
fi

# -------------------------------------------
echo ""
echo "== 8. Signal handling =="

$PING 127.0.0.1 > "$TMP" 2>&1 &
PID=$!; sleep 2; kill -INT $PID 2>/dev/null; wait $PID 2>/dev/null
OUT=$(cat "$TMP")
if echo "$OUT" | grep -q "ping statistics" && echo "$OUT" | grep -q "packets transmitted"; then
    pass "SIGINT prints statistics before exit"
else
    fail "SIGINT stats" "stats on Ctrl+C" "not found"
fi

# -------------------------------------------
echo ""
echo "== 9. Reference comparison =="

MY_HDR=$(run_ping 2 127.0.0.1 | head -1)
REF_HDR=$($REF -c 1 127.0.0.1 2>&1 | head -1)
if [ "$MY_HDR" = "$REF_HDR" ]; then pass "Header matches reference"
else fail "Header vs ref" "$REF_HDR" "$MY_HDR"; fi

MY_R=$(run_ping 2 127.0.0.1 | sed -n '2p' | sed 's/time=[^ ]*/time=X/')
REF_R=$($REF -c 1 127.0.0.1 2>&1 | sed -n '2p' | sed 's/time=[^ ]*/time=X/')
if [ "$MY_R" = "$REF_R" ]; then pass "Reply format matches reference"
else fail "Reply vs ref" "$REF_R" "$MY_R"; fi

MY_S=$(run_ping 3 127.0.0.1 | grep "ping statistics")
REF_S=$($REF -c 2 127.0.0.1 2>&1 | grep "ping statistics")
if [ "$MY_S" = "$REF_S" ]; then pass "Stats header matches reference"
else fail "Stats vs ref" "$REF_S" "$MY_S"; fi

# -------------------------------------------
echo ""
echo "== 10. Bonus: -c (count) =="

OUT=$($PING -c 3 127.0.0.1 2>&1)
SENT=$(echo "$OUT" | grep "packets transmitted" | grep -oE "^[0-9]+")
RECV=$(echo "$OUT" | grep -c "icmp_seq=")
if [ "$SENT" = "3" ] && [ "$RECV" -eq 3 ]; then
    pass "-c 3: sends exactly 3 packets and exits"
else
    fail "-c 3" "3 sent, 3 received" "sent=$SENT recv=$RECV"
fi

# -------------------------------------------
echo ""
echo "== 11. Bonus: -w (deadline) =="

START=$(date +%s)
OUT=$($PING -w 3 127.0.0.1 2>&1)
END=$(date +%s)
ELAPSED=$((END - START))
if [ "$ELAPSED" -ge 2 ] && [ "$ELAPSED" -le 4 ]; then
    pass "-w 3: exits after ~3 seconds (took ${ELAPSED}s)"
else
    fail "-w 3" "exit in ~3s" "took ${ELAPSED}s"
fi

# -------------------------------------------
echo ""
echo "== 12. Bonus: -s (size) =="

OUT=$($PING -c 1 -s 100 127.0.0.1 2>&1)
HDR=$(echo "$OUT" | head -1)
REPLY=$(echo "$OUT" | sed -n '2p')
if echo "$HDR" | grep -q "100 data bytes" && echo "$REPLY" | grep -qE "^108 bytes from"; then
    pass "-s 100: header says 100, reply says 108 (100+8)"
else
    fail "-s 100" "100 data bytes / 108 bytes from" "hdr=$HDR reply=$REPLY"
fi

# -------------------------------------------
echo ""
echo "== 13. Verbose flag behavior =="

# Test verbose header includes process ID
OUT=$(run_ping 2 -v 127.0.0.1); HDR=$(echo "$OUT" | head -1)
if echo "$HDR" | grep -qE "^PING 127\.0\.0\.1.*id 0x[0-9a-f]+ = [0-9]+$"; then
    pass "Verbose header: includes process ID"
else
    fail "Verbose header" "PING ... id 0xXXXX = N" "$HDR"
fi

# Test verbose with ICMP errors shows detailed info
OUT=$($PING -v --ttl 1 -c 1 google.com 2>&1)
if echo "$OUT" | grep -q "Time to live exceeded"; then
    pass "Verbose TTL=1: shows error message"
else
    fail "Verbose TTL=1" "Time to live exceeded" "$(echo "$OUT" | grep -v PING | head -3)"
fi

# Test verbose shows IP header dump for errors
if echo "$OUT" | grep -q "IP Hdr Dump"; then
    pass "Verbose TTL=1: shows IP header dump"
else
    fail "Verbose TTL=1" "IP Hdr Dump" "$(echo "$OUT" | grep -E '(IP|ICMP|Vr HL)' | head -2)"
fi

# Test verbose shows ICMP details for errors
if echo "$OUT" | grep -qE "ICMP: type [0-9]+, code [0-9]+"; then
    pass "Verbose TTL=1: shows ICMP details"
else
    fail "Verbose TTL=1" "ICMP: type N, code N" "$(echo "$OUT" | grep 'ICMP:')"
fi

# Test verbose shows parsed IP header
if echo "$OUT" | grep -q "Vr HL TOS"; then
    pass "Verbose TTL=1: shows parsed IP header"
else
    fail "Verbose TTL=1" "Vr HL TOS header line" "$(echo "$OUT" | grep 'Vr')"
fi

# -------------------------------------------
echo ""
echo "== 14. Bonus: --ttl =="

OUT=$($PING --ttl 1 -c 1 google.com 2>&1)
if echo "$OUT" | grep -q "Time to live exceeded"; then
    pass "--ttl 1: Time to live exceeded (non-verbose)"
else
    skip "--ttl 1" # May not work in all network environments
fi

# -------------------------------------------
echo ""
echo "== 15. Bonus: -W (linger/timeout) =="

START=$(date +%s)
OUT=$($PING -c 1 -W 2 192.0.2.1 2>&1)
END=$(date +%s)
ELAPSED=$((END - START))
if [ "$ELAPSED" -le 4 ]; then
    pass "-W 2: recv timeout works (took ${ELAPSED}s)"
else
    fail "-W 2" "exit within ~2-3s" "took ${ELAPSED}s"
fi

# -------------------------------------------
echo ""
echo "== 15. Valgrind memory check =="

if command -v valgrind &>/dev/null; then
    valgrind --leak-check=full --error-exitcode=42 \
        $PING -c 2 127.0.0.1 > /tmp/ft_ping_valgrind.txt 2>&1
    EXIT=$?
    LEAKS=$(grep -c "no leaks are possible\|All heap blocks were freed" /tmp/ft_ping_valgrind.txt)
    ERRORS=$(grep "ERROR SUMMARY" /tmp/ft_ping_valgrind.txt | grep -oE "[0-9]+ errors" | head -1)
    if [ "$EXIT" -ne 42 ] && [ "$LEAKS" -ge 1 ]; then
        pass "No memory leaks ($ERRORS)"
    else
        fail "Memory leaks" "no leaks" "$(grep -E 'definitely|indirectly|possibly' /tmp/ft_ping_valgrind.txt)"
    fi
    rm -f /tmp/ft_ping_valgrind.txt
else
    skip "Valgrind not installed (sudo apt install valgrind)"
fi

# -------------------------------------------
echo ""
echo "========================================"
echo -e " Results: ${GREEN}$PASS passed${NC}, ${RED}$FAIL failed${NC}, ${YELLOW}$SKIP skipped${NC}"
echo "========================================"

rm -f "$TMP"

if [ $FAIL -eq 0 ]; then
    echo -e "${GREEN}All tests passed!${NC}"
    exit 0
else
    echo -e "${RED}Some tests failed.${NC}"
    exit 1
fi
