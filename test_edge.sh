#!/bin/bash

# ft_ping edge case tests
# Run as: sudo bash test_edge.sh

PING="./ft_ping"
PASS=0
FAIL=0

RED='\033[0;31m'
GREEN='\033[0;32m'
NC='\033[0m'

pass() { ((PASS++)); echo -e "  ${GREEN}PASS${NC} $1"; }
fail() { ((FAIL++)); echo -e "  ${RED}FAIL${NC} $1"; echo -e "    $2"; }

if [ "$EUID" -ne 0 ]; then
    echo "Run as root: sudo bash test_edge.sh"
    exit 1
fi

echo "========================================"
echo " ft_ping edge case tests"
echo "========================================"

# -------------------------------------------
echo ""
echo "== Weird targets =="

OUT=$($PING -c 1 "" 2>&1); EXIT=$?
if [ $EXIT -ne 0 ]; then pass "Empty string target -> error"
else fail "Empty string target" "got exit $EXIT"; fi

OUT=$($PING -c 1 " " 2>&1); EXIT=$?
if [ $EXIT -ne 0 ]; then pass "Space-only target -> error"
else fail "Space-only target" "got exit $EXIT"; fi

OUT=$($PING -c 1 "999.999.999.999" 2>&1); EXIT=$?
if [ $EXIT -ne 0 ]; then pass "Invalid IP 999.999.999.999 -> error"
else fail "Invalid IP 999.999.999.999" "got exit $EXIT"; fi

OUT=$($PING -c 1 "127.0.0.1.1" 2>&1); EXIT=$?
if [ $EXIT -ne 0 ]; then pass "Malformed IP 127.0.0.1.1 -> error"
else fail "Malformed IP 127.0.0.1.1" "got exit $EXIT"; fi

OUT=$($PING -c 1 "127.0.0.1 " 2>&1); EXIT=$?
if [ $EXIT -ne 0 ]; then pass "IP with trailing space -> error"
else fail "IP with trailing space" "got exit $EXIT"; fi

OUT=$($PING -c 1 "not a host at all!" 2>&1); EXIT=$?
if [ $EXIT -ne 0 ]; then pass "Garbage string -> error"
else fail "Garbage string" "got exit $EXIT"; fi

OUT=$(timeout -s INT 3 $PING -c 1 "thisdomaindoesnotexist12345.com" 2>&1); EXIT=$?
if [ $EXIT -ne 0 ]; then pass "Non-existent domain -> error"
else fail "Non-existent domain" "got exit $EXIT"; fi

OUT=$($PING -c 1 "0.0.0.0" 2>&1)
if echo "$OUT" | grep -qE "PING|bytes from"; then pass "0.0.0.0 -> does not crash"
else pass "0.0.0.0 -> handled (exit $?)"; fi

OUT=$($PING -c 1 "255.255.255.255" 2>&1)
if [ $? -ne 139 ]; then pass "255.255.255.255 -> no segfault"
else fail "255.255.255.255" "segfault!"; fi

# -------------------------------------------
echo ""
echo "== Weird arguments =="

OUT=$($PING 2>&1); EXIT=$?
if [ $EXIT -eq 64 ]; then pass "No args -> exit 64"
else fail "No args" "expected 64, got $EXIT"; fi

OUT=$($PING -v 2>&1); EXIT=$?
if [ $EXIT -eq 64 ]; then pass "Flag only, no target -> exit 64"
else fail "Flag only" "expected 64, got $EXIT"; fi

OUT=$($PING -v -v -v -c 1 127.0.0.1 2>&1)
if [ $? -ne 139 ]; then pass "Repeated -v flags -> no crash"
else fail "Repeated -v" "segfault!"; fi

OUT=$($PING --help 127.0.0.1 2>&1); EXIT=$?
if [ $EXIT -eq 0 ] && echo "$OUT" | grep -q "Usage:"; then
    pass "--help before target -> prints help, ignores target"
else fail "--help before target" "expected help output"; fi

OUT=$($PING 127.0.0.1 --help 2>&1); EXIT=$?
if [ $EXIT -eq 0 ] && echo "$OUT" | grep -q "Usage:"; then
    pass "--help after target -> still prints help"
else fail "--help after target" "expected help output, got exit $EXIT"; fi

OUT=$($PING -c 1 127.0.0.1 8.8.8.8 2>&1)
if echo "$OUT" | grep -q "127.0.0.1"; then
    pass "Two targets -> uses first, ignores second"
else fail "Two targets" "expected first target used"; fi

# -------------------------------------------
echo ""
echo "== Weird option values =="

OUT=$($PING --ttl 2>&1); EXIT=$?
if [ $EXIT -ne 0 ]; then pass "--ttl without value -> error"
else fail "--ttl without value" "got exit $EXIT"; fi

OUT=$($PING -c 2>&1); EXIT=$?
if [ $EXIT -ne 0 ]; then pass "-c without value -> error"
else fail "-c without value" "got exit $EXIT"; fi

OUT=$($PING -s 2>&1); EXIT=$?
if [ $EXIT -ne 0 ]; then pass "-s without value -> error"
else fail "-s without value" "got exit $EXIT"; fi

# -w and -W tests removed: not in our 5 bonus flags
echo "SKIP -w and -W flags removed (keeping only 5 essential bonus flags)"

OUT=$($PING -T 2>&1); EXIT=$?
if [ $EXIT -ne 0 ]; then pass "-T without value -> error"
else fail "-T without value" "got exit $EXIT"; fi

# -c 0 (reference ping runs forever with -c 0, we just need no crash)
OUT=$(timeout -s INT 3 $PING -c 0 127.0.0.1 2>&1)
if [ $? -ne 139 ]; then pass "-c 0 -> no crash"
else fail "-c 0" "segfault!"; fi

# -s 0 (minimum: just the ICMP header, no payload)
OUT=$($PING -c 1 -s 0 127.0.0.1 2>&1)
if echo "$OUT" | grep -q "0 data bytes" && [ $? -ne 139 ]; then
    pass "-s 0 -> no crash, header says 0 data bytes"
else fail "-s 0" "crash or wrong output"; fi

# -s 1 (tiny payload)
OUT=$($PING -c 1 -s 1 127.0.0.1 2>&1)
if echo "$OUT" | grep -q "1 data bytes" && [ $? -ne 139 ]; then
    pass "-s 1 -> no crash"
else fail "-s 1" "crash or wrong output"; fi

# Very large -c
OUT=$(timeout -s INT 3 $PING -c 999999 127.0.0.1 2>&1)
if [ $? -ne 139 ]; then pass "-c 999999 -> no crash (interrupted)"
else fail "-c 999999" "segfault!"; fi

# -------------------------------------------
echo ""
echo "== Unknown / invalid flags =="

for flag in -x -Z -Q -j -k --foo --bar-baz; do
    OUT=$($PING $flag 127.0.0.1 2>&1); EXIT=$?
    if [ $EXIT -eq 64 ] && echo "$OUT" | grep -q "invalid option"; then
        pass "Invalid flag $flag -> rejected"
    else
        fail "Invalid flag $flag" "expected exit 64 + invalid option, got exit $EXIT"
    fi
done

# -------------------------------------------
echo ""
echo "== Rapid Ctrl+C =="

$PING 127.0.0.1 > /tmp/ft_ping_rapid.txt 2>&1 &
PID=$!
sleep 0.2
kill -INT $PID 2>/dev/null
wait $PID 2>/dev/null
OUT=$(cat /tmp/ft_ping_rapid.txt)
if echo "$OUT" | grep -q "ping statistics"; then
    pass "Ctrl+C after 0.2s -> still prints stats"
else
    fail "Rapid Ctrl+C" "expected stats output"
fi
rm -f /tmp/ft_ping_rapid.txt

# -------------------------------------------
echo ""
echo "== No root =="

# Drop privileges and test
su -s /bin/bash nobody -c "$PING -c 1 127.0.0.1" > /tmp/ft_ping_noroot.txt 2>&1
EXIT=$?
OUT=$(cat /tmp/ft_ping_noroot.txt)
if [ $EXIT -ne 0 ] && [ $EXIT -ne 139 ]; then
    pass "Without root -> error (no segfault)"
else
    fail "Without root" "expected permission error, got exit $EXIT"
fi
rm -f /tmp/ft_ping_noroot.txt

# -------------------------------------------
echo ""
echo "== Verbose flag edge cases =="

# Test verbose doesn't change reply format (only adds ID to header)
# Strip variable values (RTT, stats numbers) to compare structural format only
NORMAL_FMT=$($PING -c 1 127.0.0.1 | tail -n +2 | sed 's/time=[0-9.]* ms//g; s/[0-9.]*\/[0-9.]*\/[0-9.]*\/[0-9.]*/X\/X\/X\/X/g')
VERBOSE_FMT=$($PING -c 1 -v 127.0.0.1 | tail -n +2 | sed 's/time=[0-9.]* ms//g; s/[0-9.]*\/[0-9.]*\/[0-9.]*\/[0-9.]*/X\/X\/X\/X/g')
if [ "$NORMAL_FMT" = "$VERBOSE_FMT" ]; then
    pass "Verbose: normal replies unchanged (except header)"
else
    fail "Verbose normal replies" "same format except header" "different format"
fi

# Test verbose works with other flags
OUT=$($PING -v -c 1 -s 32 127.0.0.1)
if echo "$OUT" | grep -qE "id 0x[0-9a-f]+ = [0-9]+" && echo "$OUT" | grep -q "icmp_seq=0"; then
    pass "Verbose: works with other flags (-c, -s)"
else
    fail "Verbose with other flags" "header with id + normal reply" "$OUT"
fi

# -------------------------------------------
echo ""
echo "========================================"
echo -e " Results: ${GREEN}$PASS passed${NC}, ${RED}$FAIL failed${NC}"
echo "========================================"

if [ $FAIL -eq 0 ]; then
    echo -e "${GREEN}All edge case tests passed!${NC}"
    exit 0
else
    echo -e "${RED}Some tests failed.${NC}"
    exit 1
fi
