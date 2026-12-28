#!/usr/bin/python3
"""Send AT commands to the adapter: /usr/bin/python3 at.py ADDRESS 'AT+GMR' 'AT+NAME?' ..."""
import os
import select
import sys
import time

from ota import characteristic, open_kit

UUID = '0000{}-0000-1000-8000-00805f9b34fb'


def main(address, commands):
    import dbus
    api, root, dev, device = open_kit(address)
    try:
        replies, control = (characteristic(root, dev, UUID.format(u)) for u in ('ff21', 'ff22'))
        if not replies or not control:
            raise SystemExit('No AT command channel (FF21/FF22)')
        fd = api(replies, 'GattCharacteristic1').AcquireNotify({})[0].take()
        for command in commands:
            api(control, 'GattCharacteristic1').WriteValue(
                dbus.ByteArray(command.encode() + b'\r\n'), {'type': 'request'})
            got, end = b'', time.monotonic() + 3
            while not got.rstrip().endswith((b'OK', b'ERROR')) and time.monotonic() < end:
                if select.select([fd], [], [], 0.2)[0]:
                    got += os.read(fd, 512)
            print(command, '->', ' '.join(got.decode('ascii', 'replace').split()) or 'no reply', flush=True)
    finally:
        try:
            device.Disconnect()
        except dbus.DBusException:
            pass


if __name__ == '__main__':
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    main(sys.argv[1].upper(), sys.argv[2:])
