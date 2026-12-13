# WiFi Vision — ESP32 sensing node

One classic ESP32, one 2.4 GHz WPA2 router and a USB data cable.
This measures changes along a radio link, not location or body shape.

## Interstellar — live 3D view

After flashing the node (see below), use Python 3.9+ and Node 22.12+
with npm. Run from the repository root with the Python environment active:

```sh
python -m pip install pyserial 'aiohttp>=3.10,<4'
npm --prefix web ci
npm --prefix web run build
python tools/connect.py /dev/cu.usbserial-A50285BI --web
```

Only one process should read USB. Stop any previous terminal viewer first.
Open [127.0.0.1:8765](http://127.0.0.1:8765/) and keep the terminal running.
If prompted, enter credentials in the terminal. The local server forwards
only measurement fields to the browser. The ESP32 does not host the page.

The eight regions of the disc respond to normalized frequency bands, not
directions. Ice blue indicates quiet, an amber wave marks motion onset,
and missing data dims the field. The dashed trace is the activation threshold.
The art is animated even at rest. Use the status and chart for interpretation.

Drag to orbit, scroll to zoom, **R** to reset, **D** for band history,
**F** for fullscreen, **C** for clean cinema mode with camera rotation.
Press Escape or double-click the scene to restore controls. Use the Mac
screen recorder to capture the view. A WebGL 2 browser is required for 3D.

Run Python tests with `python -m unittest discover -s tests`.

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

If gateway replies are intermittent, run the viewer with `--probe-from`
followed by the computer's LAN IPv4 address. With both devices on the
same private /24, the viewer sends 20 short UDP packets per second to
the node on port 49320 until the viewer exits. Allow local network access
if macOS asks. The `udp` counter counts received test packets, not CSI
frames. A rising counter with `no_signal` points to the radio capture
path; zero suggests checking network permissions, addressing or isolation.
The node includes its LAN `ip` in USB records while connected.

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
