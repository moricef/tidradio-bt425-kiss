#!/usr/bin/env bash
# Build and check the firmware for the LT-BT8208B board (TLSR8208). Never flashes anything.
# Needs Telink's SDK, its check_fw tool and the tc32 compiler: see README.md.
set -euo pipefail
cd "$(dirname "$0")"
sdk=${B80_SDK:-toolchains/tc_ble_sdk_3412}
crc=${CHECK_FW:-toolchains/tc_ble_simple_sdk/b80_ble_sdk/script/tl_check_fw/check_fw}
tools=$(cd "${TC32:-toolchains/tc32}" && pwd)
rev=75cd3d9aa5c82a8ddd8136339bf67f71d67d9a55
out=$PWD/build
export PATH="$tools/bin:$PATH"
tx=${TX:-GPIO_PB4} rx=${RX:-GPIO_PB2}
mkdir -p "$out"
stage=$(mktemp -d); trap 'rm -rf "$stage"' EXIT
git -C "$sdk" archive "$rev" b80_ble_sdk | tar -xf - -C "$stage"
patch -s -d "$stage" -p1 < sdk.patch
src=$stage/b80_ble_sdk obj=$stage/obj; mkdir "$obj"
rm "$src/vendor/8208_module/app_att.c" "$src/vendor/8208_module/spp.c"
cp src/*.c src/*.h "$src/vendor/8208_module/"
export SLEEP=${SLEEP:-1}
(cd "$src"
 find . \( -path './vendor/8208_module/*' -o -path './vendor/common/*' -o -path './drivers/*' \
    -o -path './common/*' -o -path './application/*' -o -path './boot/*' -o -path './stack/ble/*' \
    -o -path ./div_mod.S \) \( -name '*.c' -o -name '*.S' \) -print0 |
 xargs -0 -P4 -I{} sh -c '
    o=$1/$(echo "${2#./}" | tr / _).o
    case $2 in */8208_module/main.c) f="-Os -std=gnu99 -fpack-struct -fshort-enums -fshort-wchar -fms-extensions -Wall";; *.S) f="-DMCU_STARTUP_FLASH";;
        *) f="-O2 -std=gnu99 -fpack-struct -fshort-enums -fshort-wchar -fms-extensions -finline-small-functions -Wall";; esac
    tc32-elf-gcc -c -ffunction-sections -fdata-sections $f -I. -Idrivers -Icommon -Ivendor/common \
        -DCHIP_TYPE=CHIP_TYPE_8208 -D__PROJECT_B80_MODULE__=1 -DKIT_OTA -DSLEEP=${SLEEP:-1} -DUART_TX_PIN=$3 -DUART_RX_PIN=$4 "$2" -o "$o"' \
    _ "$obj" {} "$tx" "$rx") >"$out/build.log" 2>&1 || { grep -iE 'error' "$out/build.log" | head -20; exit 1; }
name=$stage/bt425-kiss
tc32-elf-ld --gc-sections -L "$src/proj_lib" -T "$src/boot.link" \
    -Map "$name.map" -o "$name.elf" "$obj"/*.o -llt_8208 -lfirmware_encrypt
tc32-elf-objcopy -O binary "$name.elf" "$name.bin"
if [ -e private/accept_code.py ]; then # not published, see "Startup check" in README.md
    python3 -B private/accept_code.py "$name.bin" \
        "$(tc32-elf-objdump -d "$name.elf" | sed -nE 's/^ *([0-9a-f]+):.*tjl.*<otp_protection_code_check>.*/\1/p')"
fi
cp "$crc" "$stage/check_fw"; chmod +x "$stage/check_fw"
"$stage/check_fw" "$name.bin" >>"$out/build.log"
python3 -B tools/check_image.py "$name.elf"
free=$((0x844000 - 0x$(tc32-elf-nm "$name.elf" | sed -nE 's/^(\w+) . _end_bss_$/\1/p')))
((free >= 1024)) || { echo "Only $free bytes of RAM left for the stack"; exit 1; }
echo "Stack: $free bytes"
size=$(stat -c %s "$name.bin")
((size <= 61440)) || { echo "Image too large for the 60 KB update slot: $size"; exit 1; }
tc32-elf-size "$name.elf"
echo "UART TX=$tx RX=$rx"
cp "$name.elf" "$name.map" "$out/"
rm -f "$out/bt425-kiss.bin"
if [ -e private/accept_code.py ]; then
    cp "$name.bin" "$out/"; echo "Built $out/bt425-kiss.bin"
else
    echo "Built $out/bt425-kiss.elf"
    echo 'No installable image: Telink'"'"'s library would restart forever on this chip, see "Startup check" in README.md'
fi
