# KISS over BLE for the Telink TIDRADIO KIT (BT425 / LT807)

Firmware that turns the Telink version of the TIDRADIO Bluetooth programming adapter into a KISS TNC link
for apps such as APRS Connect. It is a transparent bridge between the radio's serial port and Bluetooth LE.

**Experimental: tested on one adapter only.** An image that installs correctly but fails to start can only be
repaired by opening the case. No warranty.

**This repository does not provide an installable image yet**, see [Startup check](#startup-check).

## Is it for my adapter?

Several adapters advertise as `TIDRADIO KIT`. This one reports manufacturer `EHOLDER`, model `BT425` and firmware
`LT807` in its Device Information service. The board is marked `LT-BT8208B-V1.1`.
For the JieLi version, see [PACKET-P/tidradio-bl1-kiss](https://github.com/PACKET-P/tidradio-bl1-kiss).

## What it does

- BLE KISS service, Nordic UART service and the original `FF00` service, advertised as `K1 KISS`
- 38400 baud by default
- AT commands on `FF22` (replies on `FF21`), settings kept across restarts and updates
- Bluetooth updates, both ways between this firmware and the original one
- short press: on / off; 3 s press while on: accept an update for 2 minutes (blue LED blinks)
- from 1.6: switches off after an hour without a connection (`AT+AUTOOFF`, or the web page); the button switches it on again
- from 1.6, blue LED: short flash every 2 s = nothing connected, solid = connected, fast blink = data, double flash =
  accepts an update
- sleeps between advertisements while nothing is connected

- from 1.5: after an installation over the original firmware, keeps it until `AT+FREE`, so that it can be backed up

One connection at a time. Not included: AT commands from the radio side, battery level, sleep while connected.

## Verified on the adapter

- receive and transmit with APRS Connect and a Quansheng UV-K1 (firmware 1.1)
- original to 1.3, and 1.3 to original, over Bluetooth with the case closed
- AT commands, saved settings, repeated connections

Web page, with Chromium on Linux: original put back, 1.5 installed over it without the button, original read back over Bluetooth
and identical to a backup made through the debug pads. Not tried yet: updating from one KISS version to another with the page,
other systems (Android, Windows, macOS). Radio use has not been checked again since 1.1.

Version 1.6 (auto-off, LED) has only been tested on a PC so far.

Power consumption has not been measured, and no other APRS receiver has confirmed the transmitted frames.

## Hardware

| | |
|---|---|
| Chip | Telink TLSR8208, B80 family, revision A1 (`0xFE`), marked `EP2T45`, 128 KB flash, 16 KB SRAM |
| UART | TX `PB4`, RX `PB2` |
| Button | `PB5`, active low |
| Blue LED | `PB7`, active high |
| Link state | `PB6`, high while connected |
| Three pads in a white frame | square = 3 V, middle = GND, round at the end = SWS (debug) |
| Reset | pin 19, `RESETB`, active low |

Flash: firmware slots at `0x00000` and `0x10000` (60 KB each), our settings at `0xF000`, Bluetooth address at
`0x1F000` (never erase it).

## Startup check

The chip holds the value `0x10000000` at OTP address `0x3FB4`. Telink's public BLE library only accepts chips without
a code there, and restarts forever on this one. The original firmware accepts both.

The image that runs on our adapter has a small patch for this check. We have not confirmed that Telink's licence
allows it, so neither the patch nor the image is in this source tree. Without the patch (`private/accept_code.py`),
`build.sh` stops after building and checking the ELF file, and `ota.py` refuses an image that would not start.

## Build and test

```sh
tests/run.sh    # host tests, no hardware or SDK needed
./build.sh
```

`build.sh` expects, in `toolchains/` or through the variables shown at its top:

- `tc_ble_sdk_3412`: [telink-semi/tc_ble_simple_sdk](https://github.com/telink-semi/tc_ble_simple_sdk), tag `V3.4.1.2_Patch_0005`
- `tc_ble_simple_sdk`: the same repository at V3.4.2.2, for `check_fw`
- `tc32`: Telink's tc32-elf-gcc 4.5.1

## Web page

`web/` installs and updates the firmware from Chrome or Edge, saves the original firmware, puts it back, and changes the
name and baud rate. The original firmware can't be read before it is replaced: the page reads it back right after.

```sh
web/build.sh [IMAGE]     # the latest one; without it, the page only puts the original firmware back
python3 -m http.server -b 127.0.0.1 -d build/web 8000
```

Open <http://localhost:8000>, or <http://localhost:8000/?demo> for a simulated adapter. Chrome on Linux may need
`chrome://flags/#enable-experimental-web-platform-features`. Tests: `node --test tests/web.test.mjs tests/page.test.mjs`
(the second needs Chromium).

On Linux, BlueZ keeps the services of the previous firmware. If the page can't connect after a change of firmware, run
`bluetoothctl remove ADDRESS`, reload the page and connect again.

## Tools (Linux, BlueZ, python3-dbus)

```sh
/usr/bin/python3 tools/ota.py IMAGE [ADDRESS]              # install over Bluetooth
/usr/bin/python3 tools/at.py ADDRESS 'AT+GMR' 'AT+NAME?'   # settings
```

The original firmware accepts an update without pairing or a button press. To go back to it you need a backup, which we
cannot distribute: the web page makes one when it installs version 1.5 or later.

`tools/dump.py` and `tools/flash.py` read and write the flash through the SWS pad, with
[selvalt7/esp32-telink-swire-programmer](https://github.com/selvalt7/esp32-telink-swire-programmer) on an ESP32.
They need changes to that programmer (TLSR8208 chip ID, retrying until the chip answers, pulse timing) that are not
published here because that project states no licence.

If the chip stops answering on SWS, pull `RESETB` low for a second while the tool waits for contact.

## AT commands

`AT`, `AT+GMR`, `AT+NAME?`, `AT+NAME=…` (18 ASCII characters), `AT+BAUD?`, `AT+BAUD=0..9`, `AT+RFPW?`,
`AT+RFPW=0..39` (24 = 2.9 dBm by default), `AT+LBDADDR?`, `AT+STACK?`, `AT+RST`, `AT+RESTORE`.

From 1.6: `AT+AUTOOFF?`, `AT+AUTOOFF=` 10, 30, 60, 120 minutes, or 0 for never. Applies at once.

From 1.4: `AT+OTA?` (seconds left in the update window, then 1 if the original firmware is kept), `AT+DUMP` (reads it, in
blocks of a 16-bit number and 16 bytes), `AT+FREE` (removes it and restarts). Updates are refused while it is kept.

Baud codes are those of the original: 2 = 9600, 3 = 14400, 4 = 19200, 5 = 38400, 6 = 57600, 7 = 115200, 8 = 256000,
9 = 460800, 0 = 576000, 1 = 1000000. Changes apply after `AT+RST`.

## Licence and credits

Apache License 2.0, see [LICENSE](LICENSE). `sdk.patch` modifies Telink's SDK sources (Apache 2.0, copyright Telink
Semiconductor), which are not included. The Bluetooth stack itself is a closed Telink library.

The web page is adapted from [PACKET/P's](https://github.com/PACKET-P/tidradio-bl1-kiss) (MIT), see `web/licences/`.

Thanks to [PACKET/P](https://github.com/PACKET-P/tidradio-bl1) for the notes on the original protocol. This project is not affiliated with
TIDRADIO, Telink or PACKET/P.
