"""Loopback-only viewer. Only sanitized telemetry crosses the thread boundary."""
import asyncio
from pathlib import Path
import threading
import time

from aiohttp import web

ROOT = Path(__file__).resolve().parents[1] / "web" / "dist"
HOST = "127.0.0.1:8765"


def public_frame(row):
    state = row.get("state")
    if state in ("setup", "connecting", "connected", "reconnecting", "no_signal", "udp_error"):
        return {"state": state}
    if state not in ("calibrating", "quiet", "motion"):
        return None
    bands = row.get("bands")
    if not isinstance(bands, list) or len(bands) != 8:
        return None
    limits = {"ms": (0, 2**53), "drops": (0, 2**32), "rssi": (-128, 0),
              "score": (0, 2), "threshold": (0, 10)}
    for key, (low, high) in limits.items():
        value = row.get(key)
        if type(value) not in (int, float) or not low <= value <= high:
            return None
    if any(type(x) not in (int, float) or not 0 <= x <= 1 for x in bands):
        return None
    return dict(state=state, bands=bands, **{k: row[k] for k in limits})


def latest(item, now):
    stamp, frame = item
    if now - stamp >= 2 and "bands" in frame:
        return {"state": "no_signal"}
    return frame


class Dashboard:
    def __init__(self):
        self.item = (time.monotonic(), {"state": "connecting"})

    def publish(self, row):
        frame = public_frame(row)
        if frame:
            self.item = time.monotonic(), frame

    async def stream(self, request):
        if request.host != HOST or request.headers.get("Origin") != "http://" + HOST:
            raise web.HTTPForbidden()
        ws = web.WebSocketResponse(heartbeat=10, max_msg_size=1024)
        await ws.prepare(request)

        async def send():
            previous = None
            while not ws.closed:
                frame = latest(self.item, time.monotonic())
                if frame != previous:
                    await ws.send_json(frame)
                    previous = frame
                await asyncio.sleep(.016)

        sender = asyncio.create_task(send())
        try:
            async for _ in ws:
                break
        finally:
            sender.cancel()
            await asyncio.gather(sender, return_exceptions=True)
        return ws

    def start(self):
        if not (ROOT / "index.html").is_file():
            raise SystemExit("Build web/ with npm ci and npm run build first")
        app = web.Application()
        app.router.add_get("/stream", self.stream)
        app.router.add_get("/", self.index)
        app.router.add_static("/assets", ROOT / "assets")
        loop = asyncio.new_event_loop()
        runner = web.AppRunner(app)

        async def bind():
            await runner.setup()
            await web.TCPSite(runner, "127.0.0.1", 8765).start()

        loop.run_until_complete(bind())
        threading.Thread(target=loop.run_forever, daemon=True).start()
        print(f"WiFi Vision: http://{HOST}", flush=True)

    async def index(self, request):
        return web.FileResponse(ROOT / "index.html")
