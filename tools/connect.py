"""Provision a WiFi Vision node over a local USB connection."""
import argparse
import getpass
import ipaddress
import json
import socket
import threading
import time

import serial


def local_target(address, host):
    try:
        target = ipaddress.IPv4Address(address)
        source = ipaddress.IPv4Interface(f"{host}/24")
    except ValueError:
        return None
    if target in source.network and target.is_private and target not in (
            source.ip, source.network.network_address, source.network.broadcast_address):
        return str(target)
    return None


def send_probes(host, stop, destination):
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind((host, 0))
        sock.setsockopt(socket.IPPROTO_IP, socket.IP_TTL, 1)
        failed = False
        while not stop.wait(0.05):
            target = destination.get("ip")
            if target:
                try:
                    sock.sendto(b"CSI1", (target, 49320))
                    failed = False
                except OSError as exc:
                    if not failed:
                        print(f"\nUDP unavailable: {exc}", flush=True)
                    failed = True


def command(ssid, password):
    name, key = ssid.encode(), password.encode()
    if not 1 <= len(name) <= 32 or not 8 <= len(key) <= 63:
        raise ValueError("Expected 1–32 SSID bytes and 8–63 password bytes")
    return b"W" + bytes([len(name), len(key)]) + name + key


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("--web", action="store_true", help="Serve the live local 3D view")
    parser.add_argument("--probe-from", help="Local computer IPv4 on the board's /24")
    args = parser.parse_args()
    destination = {}
    stop = threading.Event()
    if args.probe_from:
        threading.Thread(target=send_probes, args=(args.probe_from, stop, destination),
                         daemon=True).start()
    dashboard = None
    if args.web:
        from dashboard import Dashboard
        dashboard = Dashboard()
        dashboard.start()
    while True:
        try:
            read_usb(args, destination, dashboard)
        except serial.SerialException as exc:
            if not dashboard:
                raise
            destination.clear()
            dashboard.publish({"state": "no_signal"})
            print(f"\n{exc}. Retrying USB...", flush=True)
            time.sleep(2)


def read_usb(args, destination, dashboard):
    usb = serial.Serial(None, 115200, timeout=1)
    usb.dtr = usb.rts = False
    usb.port = args.port
    with usb:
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
            if dashboard:
                dashboard.publish(row)
            state = row.get("state")
            if args.probe_from:
                destination["ip"] = local_target(row.get("ip"), args.probe_from)
                if state == "connected" and not destination["ip"]:
                    print("USB only: board outside local /24; UDP probes disabled")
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
                print(f"\n{state}  udp {row.get('udp', 0)}", flush=True)
                count = 0
                start = time.monotonic()
                continue
            count += 1
            rate = count / max(0.1, time.monotonic() - start)
            print(f"\r{state:12} {rate:5.1f} Hz  {row['rssi']} dBm  "
                  f"change {row['score']:.3f}  threshold {row['threshold']:.3f}  "
                  f"drops {row['drops']}  udp {row.get('udp', 0)}   ", end="", flush=True)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print()
