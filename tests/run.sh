#!/usr/bin/env bash
# Host tests, no hardware needed.
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
export ASAN_OPTIONS=detect_leaks=0
rx() { sed -nE "s/^\+#define SPP_RXFIFO_$1[[:space:]]+([0-9]+).*/\1/p" ../sdk.patch; }
san="-DRX_SIZE=$(rx SIZE) -DRX_NUM=$(rx NUM) -g -fsanitize=address,undefined -fno-sanitize-recover=all -I. -I../src"
gcc -std=c11 -O1 -DBRIDGE_TEST -Wall -Wextra -Werror $san test.c ../src/app_att.c ../src/spp.c -o "$tmp/bridge"
gcc -Wall -DPOWER_TEST $san test_power.c -o "$tmp/power"
gcc -Wall -DPOWER_TEST -DKIT_OTA $san test_at.c -o "$tmp/at"
python3 -c '
import sys
call = lambda c, last: bytes(ord(x) << 1 for x in c.ljust(6)) + bytes([0x60 | last])
sys.stdout.buffer.write(b"\xc0\0" + call("APZK1", 0) + call("N0CALL", 1) + b"\x03\xf0>UV-K1 KISS TNC test\xc0")' | "$tmp/bridge"
"$tmp/power"
"$tmp/at"
