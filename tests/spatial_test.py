"""uv run --with playwright tests/spatial_test.py [--screenshots DIRECTORY]

Validate Room Memory, guided coverage surveys and spectral analysis with a
synthetic, fully intercepted browser stream. No ESP32 or network required.
"""
import argparse
import json
import math
import os
from pathlib import Path
from urllib.parse import urlsplit

from playwright.sync_api import expect, sync_playwright


ROOT = Path(__file__).resolve().parents[1]
HOST = "radar.test"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--screenshots", type=Path)
    args = parser.parse_args()
    html = (ROOT / "WiFi Radar.html").read_bytes()
    errors, sockets = [], []
    sensor = dict(
        uptime=180000, session=17, version="3.0.0", state="idle", progress=100,
        activity=6, threshold=38, sensitivity=65, hold=30, presence=False,
        rssi=-56, pps=20, channel=6, board="ESP32-S3", ip=HOST, hotspot="",
        bins=[5, 6, 8, 11] * 6, activeBands=0, sceneScore=11, sceneChanged=False,
        quality=96, unstable=False, calibrationSamples=239, accepted=3600, skipped=6,
        stats=dict(motions=0, changes=0, motionMs=0, activeMs=0, lastMotion=None),
        training=dict(human=0, object=0, ready=False, mismatch=False, result="idle",
                      target="unknown", progress=0, prepMs=0, match="unknown", similarity=0),
        led=dict(supported=True, ok=True, testing=False, pin=48, brightness=25,
                 heat=7, red=30, green=220, blue=60, mode="heatmap"),
        events=[], fingerprint=[105, 121, 104, 85, 67, 87, 109, 119] * 3,
        linkId="01234567", micro=[],
    )

    def handle(route):
        req = route.request
        url = urlsplit(req.url)
        if url.hostname == HOST and req.method == "GET":
            if url.path == "/":
                return route.fulfill(body=html, content_type="text/html; charset=utf-8")
            if url.path == "/api/status":
                return route.fulfill(json=sensor)
            if url.path == "/api/history":
                return route.fulfill(json=dict(session=sensor["session"], points=[]))
            if url.path == "/favicon.ico":
                return route.fulfill(status=204)
        errors.append(req.url)
        return route.abort()

    def socket(ws):
        if ws.url != f"ws://{HOST}/ws":
            errors.append(ws.url)
            return ws.close()
        sockets.append(ws)
        ws.send(json.dumps(sensor))

    with sync_playwright() as pw:
        opts = {}
        if os.name == "nt" and not Path(pw.chromium.executable_path).exists():
            opts["channel"] = "msedge"
        browser = pw.chromium.launch(headless=True, **opts)
        context = browser.new_context(viewport={"width": 1440, "height": 930})
        context.route("**/*", handle)
        context.route_web_socket("**/*", socket)
        page = context.new_page()
        page.on("pageerror", lambda error: errors.append(str(error)))
        page.set_default_timeout(5000)

        def field(name):
            return page.locator("#sp-" + name)

        def capture(name):
            for width in (320, 390, 1440):
                page.set_viewport_size({"width": width, "height": 920})
                page.wait_for_function("document.fonts.status === 'loaded'")
                page.wait_for_timeout(40)
                assert page.evaluate("document.body.scrollWidth <= innerWidth"), (name, width)
                assert not errors, errors
                if args.screenshots:
                    args.screenshots.mkdir(exist_ok=True, parents=True)
                    page.screenshot(path=args.screenshots / f"spatial-{name}-{width}.png", full_page=True)

        def advance(frames=1, **fields):
            for _ in range(frames):
                sensor.update(fields)
                sensor["uptime"] += 250
                sockets[-1].send(json.dumps(sensor))
            page.wait_for_timeout(45)

        def go(section):
            page.goto(f"http://{HOST}/#lab/{section}")
            expect(field({"memory": "profileName", "mapping": "grid", "micro": "wave"}[section])).to_be_visible()

        def record(name):
            field("profileName").fill(name)
            field("capture").click()
            expect(field("cancelProfile")).to_be_visible()
            advance(18)
            expect(field("cancelProfile")).to_be_hidden()

        go("memory")
        expect(field("capture")).to_be_enabled()
        assert sockets
        record("Balcony door closed")
        expect(field("memTitle")).to_have_text("Balcony door closed")
        baseline = sensor["fingerprint"]
        advance(fingerprint=baseline[::-1])
        expect(field("memTitle")).to_have_text("Unfamiliar pattern")
        record("Balcony door open")
        expect(field("memTitle")).to_have_text("Balcony door open")
        field("profiles").locator(".sp-choice").nth(1).click()
        capture("memory")
        record("Other <b>label</b>")
        expect(field("memTitle")).to_have_text("Similar profiles")
        expect(field("profiles").locator("b")).to_have_count(0)
        remove = field("profiles").locator(".sp-delete").first
        remove.click()
        remove.click()
        expect(field("memoryCount")).to_have_text("2 / 8")
        advance(quality=30, unstable=True)
        expect(field("capture")).to_be_disabled()
        advance(linkId="00001111", quality=96, unstable=False)
        expect(field("memoryCount")).to_have_text("0 / 8")
        advance(linkId="01234567")
        expect(field("memoryCount")).to_have_text("2 / 8")
        field("profileName").fill("Interrupted recording")
        field("capture").click()
        advance(10)
        advance(10, fingerprint=baseline)
        # A silent change of shape also invalidates the first quiet interval.
        expect(field("cancelProfile")).to_be_visible()
        expect(field("memoryMessage")).to_contain_text("Signal shifted")
        advance(4, state="motion", activity=82)
        advance(4, state="idle", activity=5)
        expect(field("cancelProfile")).to_be_visible()
        advance(unstable=True)
        expect(field("cancelProfile")).to_be_hidden()
        advance(unstable=False)

        go("mapping")
        field("rows").select_option("2")
        field("cols").select_option("3")
        field("room").fill("Reading room")
        field("room").press("Tab")
        expect(field("grid").locator("button")).to_have_count(6)
        for i, score in enumerate([77, 12, 49, 88, 39]):
            field("grid").locator("button").nth(i).click()
            field("startWalk").click()
            advance(20, activity=5, state="idle")
            expect(field("walkTitle")).to_have_text("Walk now")
            advance(16, activity=score, state="motion" if score > 38 else "idle")
            expect(field("tested")).to_have_text(f"{i+1} / 6")
        expect(field("covered")).to_have_text("4 / 5")
        expect(field("advice")).to_contain_text("B1")
        field("next").click()
        expect(field("startWalk")).to_have_text("Measure C2")
        capture("mapping")
        advance(threshold=40)
        expect(field("startWalk")).to_be_disabled()
        advance(threshold=38, linkId="00001111")
        expect(field("tested")).to_have_text("0 / 12")
        advance(linkId="01234567")
        expect(field("tested")).to_have_text("5 / 6")
        field("clearMap").click()
        field("clearMap").click()
        expect(field("tested")).to_have_text("0 / 6")

        go("micro")
        # A rolling one-second buffer overlaps by 75% per frame. Recover
        # 0.25 Hz at 20 samples/s instead of counting duplicated samples.
        for _ in range(84):
            end = sensor["uptime"] + 250
            data = [[t, round(58 * math.sin(t * math.tau / 4000) + 10 * math.sin(t * math.tau / 1400))]
                    for t in range(end - 950, end + 1, 50)]
            advance(micro=data, state="idle", activity=7)
        expect(field("rate")).to_have_text("20.0 Hz")
        expect(field("peak")).to_have_text("Peak 0.25 Hz")
        expect(field("rhythm")).to_have_text("Slow repeating pattern")
        capture("micro")
        advance(4, micro=[])
        expect(field("peak")).to_have_text("—")
        expect(field("span")).to_have_text("0.0 s")
        sensor["uptime"] += 2500
        for _ in range(29):
            end = sensor["uptime"] + 250
            advance(micro=[[t, 0] for t in range(end - 950, end + 1, 50)])
        expect(field("rhythm")).to_have_text("Very little variation")
        field("restart").click()
        expect(field("span")).to_have_text("0.0 s")
        assert not errors, errors
        browser.close()
        print("Spatial checks passed using mocked Wi-Fi data.")


if __name__ == "__main__":
    main()
