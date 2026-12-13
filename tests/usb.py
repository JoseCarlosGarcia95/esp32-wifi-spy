"""Verify setup, malformed-command handling and reboot without a WiFi key."""
import json
import sys
import time

import serial


def setup(port):
    deadline = time.monotonic() + 12
    while time.monotonic() < deadline:
        try:
            row = json.loads(port.readline())
        except ValueError:
            continue
        if isinstance(row, dict) and row.get("state") == "setup":
            assert row["sensor"] == "csi" and row["v"] == 1
            return row
    raise TimeoutError("No setup message")


with serial.Serial(sys.argv[1], 115200, timeout=1) as usb:
    usb.dtr = usb.rts = False
    first = setup(usb)
    usb.write(b"W\xff\xff")
    second = setup(usb)
    assert second["seq"] > first["seq"]
    usb.rts = True
    time.sleep(0.15)
    usb.reset_input_buffer()
    usb.rts = False
    boot = setup(usb)
    assert boot["seq"] == 0 and boot["node"] == first["node"]
    print("USB setup, invalid length rejection and reset OK")
