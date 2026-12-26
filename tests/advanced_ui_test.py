"""uv run --with playwright tests/advanced_ui_test.py [--screenshots DIRECTORY]

Run the packaged UI against in-memory sensor snapshots. No device is contacted.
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
            if req.method == "POST" and url.path in ("/api/led", "/api/train", "/api/homekit"):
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
        expect(find("#homeShortcut")).to_be_hidden()
        assert sockets and "/api/history" in gets, (sockets, gets)
        capture("overview", 1440)
        navigate("training")
        expect(find("#humanCount")).to_contain_text("2")
        expect(find("#objectCount")).to_contain_text("3")
        update(quality=42, unstable=True)
        expect(find("#sampleQuality")).to_have_attribute("data-status", "unstable")
        expect(find("#qualityHint")).to_have_text("Unstable sampling")
        expect(find("#trainHuman")).to_be_disabled()
        expect(find("#trainObject")).to_be_disabled()
        expect(find("#trainingNotice")).to_be_visible()
        capture("unstable", 390)
        update(quality=95, unstable=False)
        expect(find("#sampleQuality")).to_have_attribute("data-status", "stable")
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
        # Standalone builds omit Home. Older HomeKit builds are read-only.
        expect(find("#appleHome")).to_be_hidden()
        expect(find("#homeJump")).to_be_hidden()
        before = len(posts)
        home = dict(paired=False, ready=False, display=True, filter=False,
                    motion=False, occupied=False, valid=False)
        led.update(supported=False)
        update(board="ESP32", state="calibrating", homekit=home)
        expect(find("#homePairing")).to_have_text("Starting")
        expect(find("#homeMotion")).to_have_text("—")
        expect(find("#homeSignal")).to_contain_text("Calibrating")
        expect(find("#homeSetup")).to_be_hidden()
        home.update(ready=True, valid=True)
        update(state="idle")
        expect(find("#homePairing")).to_have_text("Ready to pair")
        expect(find("#homeButton")).to_contain_text("lower button")
        expect(find("#homeSetup")).to_contain_text("Add Anyway")
        expect(find("#homeDisplay")).to_have_text("On")
        expect(find("#homeFilter")).to_have_text("Off")
        expect(find("#homeSwitches b")).to_have_text(["Radar Display", "Noise Filter", "Calibrate Radar"])
        expect(find("#homeGestures")).to_be_hidden()
        capture("apple-setup", 320)
        update(board="ESP32-C3")
        expect(find("#homeButton")).to_contain_text("Tap BOOT")
        home.update(paired=True, occupied=True, display=False, filter=True)
        update()
        expect(find("#homeSetup")).to_be_hidden()
        expect(find("#homePairing")).to_have_text("Paired")
        expect(find("#homeMotion")).to_have_text("Clear")
        expect(find("#homeOccupancy")).to_have_text("Occupied")
        expect(find("#homeDisplay")).to_have_text("Off")
        expect(find("#homeFilter")).to_have_text("On")
        expect(find("#homeLegacy")).to_be_visible()
        expect(find("#homeConfig")).to_be_hidden()
        expect(find("#appleHome button:visible, #appleHome input:visible")).to_have_count(0)
        expect(find("#homeGestures b")).to_have_text(["Button 1", "Button 2", "Button 3"])
        expect(find("#homeGestures span")).to_have_text(["Untrained"] * 3)
        expect(find("#homeGestures strong")).to_have_text(["0 / 3"] * 3)
        expect(find("#homeControls")).to_contain_text("Single Press")
        sig = dict(names=["Double wave", "Sweep", "", "Fan", "", ""], counts=[3, 1, 0, 3, 0, 0])
        update(signatures=sig)
        expect(find("#homeGestures span")).to_have_text(["Double wave", "Sweep", "Untrained"])
        expect(find("#homeGestures strong")).to_have_text(["3 / 3", "1 / 3", "0 / 3"])
        expect(find("#homeGestures .on")).to_have_count(1)
        capture("apple-paired", 1440)
        capture("apple-paired-phone", 390)
        sig.update(names=["LongGestureName12345", "<b>Sweep</b>", "Tap"], counts=[3, 2, 1], mismatch=True)
        update()
        expect(find("#homeGesture2")).to_have_text("<b>Sweep</b>")
        expect(find("#homeGesture2 b")).to_have_count(0)
        expect(find("#homeCount2")).to_have_text("2 / 3")
        expect(find("#homeMismatch")).to_be_visible()
        expect(find("#homeGestures .on")).to_have_count(0)
        capture("apple-long-label", 320)
        assert find("#appleHome").evaluate("el => el.scrollWidth <= el.clientWidth")
        del status["signatures"]
        home.update(motion=True)
        update(state="motion")
        expect(find("#homeMotion")).to_have_text("Detected")
        home.update(valid=False)
        update(state="no_signal")
        expect(find("#sampleQuality")).to_have_attribute("data-status", "waiting")
        expect(find("#qualityName")).to_have_text("—")
        expect(find("#homeOccupancy")).to_have_text("—")
        expect(find("#homeSignal")).to_be_visible()
        page.click('#appleHome a[href="#training"]')
        expect(find("#training")).to_be_visible()
        navigate("settings")
        for mode in ("gestures", "noise"):
            page.click(f'#appleHome a[href="#lab/{mode}"]:visible')
            expect(find("#labSwitch")).to_have_value(mode)
            navigate("settings")
        assert len(posts) == before

        # The TTGO exposes the full status and a shortcut directly to the card.
        navigate("overview")
        home.update(ready=True, paired=True, valid=True, display=True, filter=False,
                    motion=True, occupied=True, alerts=True, strong=True, changed=True,
                    rotate=True, calibrating=False, page=0, rotateSeconds=10,
                    strongThreshold=75, accessory="WiFi Radar A1F2")
        # Unexpected private fields from a future or malformed frame must stay out of the UI.
        home.update(pin="821-47-395", controller="private-controller-fixture")
        update(board="ESP32", state="motion", activity=83)
        expect(find("#homeShortcut")).to_be_visible()
        expect(find("#homeShortcut")).to_have_attribute("href", "#settings/home")
        capture("apple-overview", 320)
        page.click("#homeShortcut")
        expect(page).to_have_url(f"http://{IP}/#settings/home")
        expect(find("#settings")).to_be_visible()
        expect(find("#homeTitle")).to_be_in_viewport()
        expect(find("#homeName")).to_have_text(home["accessory"])
        expect(find("#homeLegacy")).to_be_hidden()
        expect(find("#homeConfig")).to_be_visible()
        expect(find("#homePages")).to_be_visible()
        expect(find("#homeStrong")).to_have_text("Detected")
        expect(find("#homeChange")).to_have_text("Open")
        expect(find("#homeHold")).to_have_text("30 s")
        expect(find("#homeReadings b")).to_have_text(["83 / 100", "95 / 100", "-54 dBm", "20 Hz", "2", "1"])
        expect(find("#homeChannel")).to_have_text("6")
        expect(find('[data-home-page="0"]')).to_have_attribute("aria-pressed", "true")
        for field in ("pin", "controller"):
            assert home[field] not in page.content()
        for width in (320, 390, 1440):
            capture(f"apple-settings-{width}", width)
            assert find("#appleHome").evaluate("el => el.scrollWidth <= el.clientWidth")
        assert len(posts) == before

        # Only the changed field is posted. External updates must not echo writes.
        for key in ("alerts", "filter", "display", "rotate"):
            selector = f'[data-home-key="{key}"]'
            toggle = find(selector)
            expect(toggle).to_be_visible()
            original = home[key]
            expect(toggle).to_have_attribute("aria-checked", json.dumps(original))
            submit(selector, "homekit", {key: not original})
            assert posts[-1][1][key] is (not original)
            home[key] = not original
            update()
            expect(toggle).to_have_attribute("aria-checked", json.dumps(not original))
            if key == "alerts":
                expect(find("#homeSignal")).to_contain_text("paused")
                expect(find("#appleHome dd")).to_have_text(["—"] * 4)
                expect(find("#homeActivity")).to_have_text("83 / 100")
            home[key] = original
            update()
            expect(toggle).to_have_attribute("aria-checked", json.dumps(original))
        assert len(posts) == before + 4

        for selector, key, value in (("#homeInterval", "rotateSeconds", 25),
                                     ("#homeThreshold", "strongThreshold", 82)):
            slider = find(selector)
            expect(slider).to_be_visible()
            expect(slider).to_have_value(str(home[key]))
            before = len(posts)
            slider.evaluate("(el, n) => { el.value = n; }", value)
            slider.dispatch_event("input")
            expect(find(selector + "Value")).to_contain_text(str(value))
            update(activity=value)
            expect(find("#homeActivity")).to_contain_text(str(value))
            expect(slider).to_have_value(str(value))
            assert len(posts) == before
            with page.expect_response("**/api/homekit"):
                slider.dispatch_event("change")
            assert posts[before:] == [("/api/homekit", {key: value})]
            home[key] = value
            update()
            expect(slider).to_have_value(str(value))

        submit('[data-home-page="2"]', "homekit", {"page": 2})
        home.update(page=2, rotate=False)
        update()
        expect(find('[data-home-page="2"]')).to_have_attribute("aria-pressed", "true")
        expect(find('[data-home-page="0"]')).to_have_attribute("aria-pressed", "false")
        expect(find('[data-home-key="rotate"]')).to_have_attribute("aria-checked", "false")
        before = len(posts)
        page.click("#homeCalibrate")
        expect(find("#modal")).to_be_visible()
        page.click("#cancel")
        page.click("#homeCalibrate")
        expect(find("#modal")).to_be_visible()
        assert len(posts) == before
        submit("#confirm", "homekit", {"calibrate": True})
        home.update(calibrating=True, valid=False)
        update(state="calibrating")
        expect(find("#homeCalibrate")).to_be_disabled()
        expect(find("#homeSignal")).to_contain_text("Calibrating")

        # The C3 keeps ordinary controls but has no selectable display pages.
        home.update(page=-1, valid=True, calibrating=False, strong=False, changed=False)
        update(board="ESP32-C3", state="idle")
        expect(find("#homePages")).to_be_hidden()
        expect(find("#homeInterval")).to_be_hidden()
        expect(find('[data-home-key="rotate"]')).to_be_hidden()
        expect(find('[data-home-key="display"]')).to_be_visible()
        expect(find("#homeCalibrate")).to_be_enabled()
        expect(find("#homeThreshold")).to_be_visible()
        expect(find("#homeStrong")).to_have_text("Clear")
        expect(find("#homeChange")).to_have_text("Closed")
        capture("apple-c3", 390)
        del status["homekit"]
        update(state="idle")
        expect(find("#appleHome")).to_be_hidden()
        expect(find("#homeJump")).to_be_hidden()
        navigate("overview")
        expect(find("#homeShortcut")).to_be_hidden()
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
