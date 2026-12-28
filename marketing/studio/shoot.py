"""Render stills or video frames from studio.html in headless Chromium.
usage: python3 shoot.py stills OUTDIR
       python3 shoot.py frames OUTDIR FPS DURATION [START_FRAME END_FRAME]
"""
import sys, os, subprocess, time, http.server, threading, functools
from playwright.sync_api import sync_playwright

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)   # serve marketing/, so the page can load ../parts
handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=ROOT)
class Quiet(handler.func):
    def log_message(self, *a): pass
srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=ROOT))
threading.Thread(target=srv.serve_forever, daemon=True).start()
port = srv.server_address[1]

mode, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
args = ["--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--ignore-gpu-blocklist"]
CHROMIUM = os.environ.get("NFPGA_CHROMIUM")   # optional browser to use instead of Playwright's own download
with sync_playwright() as p:
    b = p.chromium.launch(executable_path=CHROMIUM, args=args + ["--no-sandbox"]) if CHROMIUM else p.chromium.launch(args=args)
    if mode == "stills":
        only = sys.argv[3].split(",") if len(sys.argv) > 3 else None
        for name, (w, h) in {"hero": (2400, 1500), "carts": (2400, 1500), "front": (2400, 1100),
                             "top": (2000, 1400), "nes": (2000, 1400), "ports": (2000, 1300), "rear": (2000, 1300), "parts": (2400, 1500),
                             "side": (2000, 1300)}.items():
            if only and name not in only: continue
            pg = b.new_page(viewport={"width": w, "height": h})
            pg.goto(f"http://127.0.0.1:{port}/studio/studio.html?mode=still&w={w}&h={h}")
            pg.wait_for_function("window.ready === true", timeout=180000)
            pg.evaluate(f"still('{name}')")
            pg.screenshot(path=f"{out}/{name}.png")
            pg.close(); print("still", name, flush=True)
    else:
        fps, dur = int(sys.argv[3]), float(sys.argv[4])
        n = int(fps * dur)
        a = int(sys.argv[5]) if len(sys.argv) > 5 else 0
        z = int(sys.argv[6]) if len(sys.argv) > 6 else n
        pg = b.new_page(viewport={"width": 1920, "height": 1080})
        pg.goto(f"http://127.0.0.1:{port}/studio/studio.html?mode=video&w=1920&h=1080")
        pg.wait_for_function("window.ready === true", timeout=180000)
        t0 = time.time()
        for i in range(a, z):
            pg.evaluate(f"film({i / fps})")
            pg.screenshot(path=f"{out}/f{i:05d}.png")
            if i % 60 == 0: print("frame", i, f"{time.time() - t0:.0f}s", flush=True)
    b.close()
srv.shutdown()
