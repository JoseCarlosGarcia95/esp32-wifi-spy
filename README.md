# WiFi Vision — ESP32 sensing node

One classic ESP32, one 2.4 GHz WPA2 router and a USB data cable.
This measures changes along a radio link, not location or body shape.

## Run

Install Python 3 and PlatformIO Core. Replace the port below with the one
shown by `pio device list`. Back up existing firmware before uploading.

```sh
python3 -m venv .venv
source .venv/bin/activate
python -m pip install platformio pyserial
pio run
pio run -t upload --upload-port /dev/cu.usbserial-A50285BI
python tools/connect.py /dev/cu.usbserial-A50285BI
```

For an already flashed node, skip the two `pio run` commands. Enter the
network name and password at the local prompts. Credentials travel over
USB and live in RAM until reset. Press EN to change networks or retry
after a wrong password. Ctrl+C closes the viewer.

Keep the board and router fixed, several metres apart. Stay still during
`calibrating` (at least 10 seconds and 101 frames). Watch 10 seconds of
`quiet`, cross the link three times and compare `motion` with your timing.
Check the measured rate and drops. Disconnect and restore the AP to test
`reconnecting` and recalibration. `no_signal` means no usable frames;
check that the gateway answers pings and that the link uses OFDM.

## Serial protocol

115200 8N1. Ignore boot text. During `setup` send byte `W`, two unsigned
one-byte UTF-8 lengths (SSID 1–32, password 8–63), then both byte strings.
Output is one JSON object per line. `v`, `node` (last three MAC bytes),
`sensor`, `seq`, `ms` (uptime), `state` and `drops` identify each record.
Sample records add `rssi` in dBm, eight normalized LLTF magnitude `bands`
in frequency order, smoothed L1 change `score` and the activation `threshold`.
The node probes its own gateway every 50 ms; actual sample rate depends
on the AP. A 1.5 s sample gap restarts calibration. Timestamps from
different boards are not synchronized.

## Native signal tests

```sh
cc -Wall -Wextra -Werror tests/motion.c -lm -o .motion-test
./.motion-test
```
