"""Provision a WiFi Vision node over a local USB connection."""
import argparse
import getpass
import json
import time

import serial


def command(ssid, password):
    name, key = ssid.encode(), password.encode()
    if not 1 <= len(name) <= 32 or not 8 <= len(key) <= 63:
        raise ValueError("Expected 1–32 SSID bytes and 8–63 password bytes")
    return b"W" + bytes([len(name), len(key)]) + name + key


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    args = parser.parse_args()
    with serial.Serial(args.port, 115200, timeout=1) as usb:
        usb.dtr = usb.rts = False
        print("Waiting for setup. Press EN if the board is already connected.")
        packet = None
        sent = 0
        start = time.monotonic()
        count = 0
        while True:
            try:
                row = json.loads(usb.readline())
            except (ValueError, UnicodeError):
                continue
            if not isinstance(row, dict) or row.get("v") != 1 or row.get("sensor") != "csi":
                continue
            state = row["state"]
            if state == "setup":
                if packet is None:
                    packet = command(input("2.4 GHz SSID: "), getpass.getpass("WiFi password: "))
                    usb.reset_input_buffer()
                    continue
                if time.monotonic() - sent > 2:
                    usb.write(packet)
                    sent = time.monotonic()
                continue
            packet = None
            if "bands" not in row:
                print(f"\n{state}", flush=True)
                count = 0
                start = time.monotonic()
                continue
            count += 1
            rate = count / max(0.1, time.monotonic() - start)
            print(f"\r{state:12} {rate:5.1f} Hz  {row['rssi']} dBm  "
                  f"change {row['score']:.3f}  threshold {row['threshold']:.3f}  "
                  f"drops {row['drops']}   ", end="", flush=True)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print()
