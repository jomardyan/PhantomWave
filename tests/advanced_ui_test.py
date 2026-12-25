"""uv run --with playwright tests/advanced_ui_test.py [--screenshots DIRECTORY]

Run the packaged UI against an in-memory v2 sensor. No device is contacted.
"""
import argparse
import json
import os
from pathlib import Path
import re
from urllib.parse import urlsplit

from playwright.sync_api import expect, sync_playwright


ROOT = Path(__file__).resolve().parents[1]
IP = "192.168.10.24"


def event(number, when, kind, peak, duration, match="unknown"):
    return dict(id=number, at=when, type=kind, peak=peak, duration=duration,
                match=match, interrupted=False)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--screenshots", type=Path)
    args = parser.parse_args()
    html = (ROOT / "WiFi Radar.html").read_bytes()
    posts, sockets, errors, gets = [], [], [], []
    training = dict(human=2, object=3, ready=False, mismatch=False, result="idle",
                    target="unknown", progress=0, prepMs=0, match="unknown", similarity=0)
    led = dict(supported=True, ok=True, testing=False, pin=48, brightness=25,
               heat=60, red=30, green=220, blue=60, mode="heatmap")
    status = dict(
        uptime=180000, session=1, version="2.0", state="idle", progress=100,
        activity=7, threshold=38, sensitivity=65, hold=30, presence=True,
        rssi=-54, pps=20, channel=6, board="ESP32-S3", ip=IP, hotspot="",
        bins=[5, 6, 8, 11] * 6, activeBands=0, sceneScore=11, sceneChanged=False,
        quality=96, unstable=False, calibrationSamples=239, accepted=3600, skipped=6,
        stats=dict(motions=2, changes=1, motionMs=5400, activeMs=0, lastMotion=174000),
        training=training, led=led,
        events=[event(6, 174000, "idle", 78, 3400, "human"),
                event(5, 170600, "motion", 78, 3400, "human"),
                event(4, 161000, "restored", 86, 9000),
                event(3, 152000, "changed", 86, 9000),
                event(2, 148000, "idle", 62, 2000, "object"),
                event(1, 146000, "motion", 62, 2000, "object")],
    )
    trace = [[120000 + k * 500, 70 if 50 <= k < 56 or 102 <= k < 109 else k % 9 + 3,
              -53 + k % 3, 19 + k % 3] for k in range(120)]

    def handle(route):
        req = route.request
        url = urlsplit(req.url)
        if url.scheme == "http" and url.netloc == IP:
            if req.method == "GET":
                gets.append(url.path)
                if url.path == "/":
                    return route.fulfill(body=html, content_type="text/html; charset=utf-8")
                if url.path == "/api/status":
                    return route.fulfill(json=status)
                if url.path == "/api/history":
                    return route.fulfill(json=dict(session=1, points=trace))
            if req.method == "POST" and url.path in ("/api/led", "/api/train"):
                posts.append((url.path, req.post_data_json))
                return route.fulfill(json={"ok": True})
        errors.append(f"Unexpected request {req.method} {req.url}")
        return route.abort()

    def socket(ws):
        if ws.url != f"ws://{IP}/ws":
            errors.append(f"Unexpected socket {ws.url}")
            return ws.close()
        sockets.append(ws)
        ws.send(json.dumps(status))

    def update(**fields):
        status.update(fields)
        status["uptime"] += 250
        sockets[-1].send(json.dumps(status))

    with sync_playwright() as pw:
        opts = {}
        if os.name == "nt" and not Path(pw.chromium.executable_path).exists():
            opts["channel"] = "msedge"
        browser = pw.chromium.launch(headless=True, **opts)
        context = browser.new_context(viewport={"width": 1440, "height": 940},
                                      accept_downloads=True, service_workers="block")
        context.route("**/*", handle)
        context.route_web_socket("**/*", socket)
        page = context.new_page()
        page.on("pageerror", lambda exc: errors.append(str(exc)))
        page.set_default_timeout(5000)
        find = page.locator

        def capture(name, width):
            page.set_viewport_size({"width": width, "height": 920})
            page.wait_for_function("document.fonts.status === 'loaded'")
            assert page.evaluate("document.body.scrollWidth <= innerWidth"), (name, width)
            assert not errors, errors
            if args.screenshots:
                args.screenshots.mkdir(exist_ok=True, parents=True)
                page.screenshot(path=args.screenshots / f"advanced-{name}.png", full_page=True)

        def navigate(section):
            page.click(f'nav a[href="#{section}"]')
            expect(find("#" + section)).to_be_visible()

        def submit(selector, path, body):
            before = len(posts)
            with page.expect_response("**/api/" + path):
                page.click(selector)
            assert posts[before:] == [("/api/" + path, body)], posts[before:]

        page.goto(f"http://{IP}/")
        expect(find(".pill.online")).to_be_visible()
        expect(find("#ledLink")).to_be_visible()
        assert sockets and "/api/history" in gets, (sockets, gets)
        capture("overview", 1440)
        navigate("training")
        expect(find("#humanCount")).to_contain_text("2")
        expect(find("#objectCount")).to_contain_text("3")
        update(quality=42, unstable=True)
        expect(find("#trainHuman")).to_be_disabled()
        expect(find("#trainObject")).to_be_disabled()
        expect(find("#trainingNotice")).to_be_visible()
        capture("unstable", 390)
        update(quality=95, unstable=False)
        expect(find("#trainHuman")).to_be_enabled()
        submit("#trainHuman", "train", {"action": "human"})
        training.update(target="human", prepMs=2700, result="preparing")
        update()
        expect(find("#cancelTraining")).to_be_visible()
        expect(find("#trainObject")).to_be_disabled()
        expect(find("#resetExamples")).to_be_disabled()
        training.update(prepMs=0, progress=50, result="recording")
        update(state="motion", activity=76, activeBands=18, bins=[63, 81, 57, 15] * 6)
        expect(find("#trainNumber")).to_contain_text(re.compile("50|4"))
        capture("recording", 390)
        capture("training", 1440)
        training.update(human=3, progress=100, result="accepted", target="unknown", ready=True)
        update(state="idle", activity=8, activeBands=0)
        expect(find("#humanCount")).to_contain_text("3")
        expect(find("#cancelTraining")).to_be_hidden()
        submit("#trainObject", "train", {"action": "object"})
        training.update(result="recording", target="object", progress=25)
        update()
        expect(find("#cancelTraining")).to_be_visible()
        submit("#cancelTraining", "train", {"action": "cancel"})
        training.update(result="cancelled", target="unknown", progress=0)
        update()
        expect(find("#cancelTraining")).to_be_hidden()
        navigate("overview")
        update(state="motion", activity=72, activeBands=18)
        expect(find("#patternName")).to_contain_text(re.compile("unknown|unclassified|unclear|no .*match|analy", re.I))
        for label, text in [("human", "walk"), ("object", "object")]:
            training.update(match=label, similarity=87)
            update()
            expect(find("#patternName")).to_contain_text(re.compile(text, re.I))
        capture("match", 390)
        navigate("events")
        expect(find("#totalMotions")).to_have_text("2")
        expect(find("#totalChanges")).to_have_text("1")
        expect(find("#eventRows .event")).to_have_count(6)
        capture("events", 1440)
        for label in ("human", "object"):
            page.select_option("#filter", label)
            expect(find("#eventRows .event")).to_have_count(1)
            with page.expect_download() as download:
                page.click("#export")
            csv = download.value.path().read_text()
            assert label in csv and "motion" in csv and len(csv.splitlines()) == 2, csv
        capture("filter", 320)
        navigate("settings")
        expect(find("#ledForm")).to_be_visible()
        expect(find("#ledBrightness")).to_have_value("25")
        expect(find("#liveBands > *")).to_have_count(24)
        expect(find("#bandCount")).to_contain_text("18")
        expect(find("#signalData")).to_contain_text("239")
        capture("settings", 1440)
        capture("settings-phone", 390)
        submit("#testLed", "led", {"test": True})
        led.update(testing=True, mode="test")
        update()
        expect(find("#testLed")).to_be_disabled()
        led.update(testing=False, mode="heatmap")
        update()
        expect(find("#testLed")).to_be_enabled()
        page.select_option("#ledPin", "38")
        find("#ledBrightness").press("Home")
        expect(find("#brightnessValue")).to_contain_text("0")
        submit("#saveLed", "led", {"brightness": 0, "pin": 38})
        led.update(brightness=0, pin=38, mode="off", red=0, green=0, blue=0)
        update()
        expect(find("#ledBrightness")).to_have_value("0")
        expect(find("#ledPin")).to_have_value("38")
        navigate("training")
        count = len(posts)
        page.click("#resetExamples")
        expect(find("#modal")).to_be_visible()
        page.click("#cancel")
        assert len(posts) == count
        page.click("#resetExamples")
        submit("#confirm", "train", {"action": "reset"})
        training.update(ready=False, result="cleared", human=0, object=0, match="unknown")
        update()
        expect(find("#humanCount")).to_contain_text("0")
        expect(find("#objectCount")).to_contain_text("0")
        capture("cleared", 320)
        assert not errors, errors
        browser.close()
        print("Advanced dashboard checks passed. All HTTP and WebSocket traffic mocked.")


if __name__ == "__main__":
    main()
