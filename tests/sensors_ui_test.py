"""uv run --with playwright tests/sensors_ui_test.py

Exercise the packed sensor dashboard. All device traffic is intercepted.
"""
import csv
import json
import os
from pathlib import Path
import re

from playwright.sync_api import expect, sync_playwright

HTML = Path(__file__).resolve().parents[1] / "WiFi Radar.html"
ORIGIN = "http://radar.local"


def layout(page):
    page.wait_for_function("document.fonts.status === 'loaded'")
    for width in (320, 390, 430, 711, 761, 831, 1024, 1291, 1392):
        page.set_viewport_size({"width": width, "height": 850})
        assert page.evaluate("""() => {
            const nodes = document.querySelectorAll('header, nav, #sensors, #sensors article, #sensorEditor, #sensorForm');
            return document.documentElement.scrollWidth <= innerWidth+1 &&
                [...nodes].every(el => el.scrollWidth <= el.clientWidth+1);
        }"""), ("Sensor layout overflow", width)


def demo(page):
    page.goto(HTML.as_uri() + "#sensors")
    loc = page.locator
    expect(loc("#sensorStatus")).to_contain_text("Simulated")
    expect(loc("#sensorList button")).to_have_count(5)
    page.click("#sensorPause")
    expect(loc("#sensorAdd")).to_be_disabled()
    layout(page)
    page.click('#sensorPins [data-pin="8"]')
    expect(loc("#sensorPinInfo")).to_contain_text("Room climate")
    expect(loc("#sensorPinInfo")).to_contain_text("Window light")
    page.click('#sensorMetrics [data-channel="1"]')
    expect(loc("#sensorStats")).to_contain_text("%")
    page.click('#sensorMetrics [data-channel="0"]')
    page.click('#sensorUnits [data-unit="F"]')
    expect(loc("#sensorStats")).to_contain_text("°F")
    page.click('#sensorRanges [data-minutes="1"]')
    page.press("#sensorChart", "ArrowLeft")
    expect(loc("#sensorPoint")).to_contain_text("°F")
    page.press("#sensorChart", "Escape")
    expect(loc("#sensorPoint")).to_be_hidden()
    with page.expect_download() as download:
        page.click("#sensorExport")
    with download.value.path().open(encoding="utf-8") as file:
        rows = list(csv.DictReader(file))
    assert 29 <= len(rows) <= 31 and rows[-1]["source"] == "simulation"
    assert 10 < float(rows[-1]["temperature_°C"]) < 30
    assert float(rows[-1]["pressure_hPa"]) > 900
    page.click("#sensorClear")
    page.click("#confirm")
    expect(loc("#sensorExport")).to_be_disabled()
    page.click('[data-slot="5"]')
    expect(loc("#sensorExport")).to_be_enabled()
    page.click("#sensorPause")
    page.click("#sensorSwitch")
    expect(loc("#sensorSwitch")).to_have_attribute("aria-checked", "true")
    page.click("#sensorAdd")
    layout(page)
    expect(loc("#sensorType option")).to_have_count(12)
    expect(loc("#sensorAddress")).to_have_value("119")
    page.select_option("#sensorAddress", "118")
    expect(loc("#sensorError")).to_contain_text("already assigned")
    page.select_option("#sensorType", "dht22")
    expect(loc("#sensorInterval")).to_have_attribute("min", "2")
    expect(loc("#sensorAddress")).to_be_hidden()
    page.select_option("#sensorPin", "8")
    expect(loc("#sensorSave")).to_be_disabled()
    page.select_option("#sensorPin", "5")
    page.fill("#sensorName", "<bad>")
    expect(loc("#sensorSave")).to_be_disabled()
    page.fill("#sensorName", "Kitchen")
    page.click("#sensorSave")
    expect(loc("#sensorTitle")).to_have_text("Kitchen")
    expect(loc("#sensorAdd")).to_be_disabled()
    page.click("#sensorEdit")
    page.uncheck("#sensorEnabled")
    page.click("#sensorSave")
    page.reload()
    page.click('[data-slot="6"]')
    expect(loc("#sensorNotice")).to_contain_text("Disabled")
    expect(loc('[data-pin="5"]')).to_contain_text("Free")
    page.click("#sensorEdit")
    page.click("#sensorRemove")
    page.click("#confirm")
    expect(loc("#sensorList button")).to_have_count(5)
    expect(loc("#sensorAdd")).to_be_enabled()
    page.click('[data-pin="6"]')
    page.click("#sensorUsePin")
    expect(loc("#sensorType")).to_have_value("analog")
    page.select_option("#sensorType", "ds18b20")
    expect(loc("#sensorPin")).to_have_value("6")
    page.click("#sensorSave")
    expect(loc("#sensorTitle")).to_have_text("DS18B20")
    expect(loc('[data-pin="6"]')).to_contain_text("DATA")


def mock(page):
    state = dict(board="ESP32", version="3.4.0", session=15, uptime=10000, ip="192.0.2.1",
                 state="idle", progress=100, activity=5, bins=[5]*24, pps=20, rssi=-58,
                 channel=1, quality=95, threshold=38, sensitivity=65, hold=30, presence=False,
                 unstable=False, events=[], hotspot="")
    modules, reads, writes = [], [], []
    missing = False

    def handle(route):
        req = route.request
        if req.url == ORIGIN + "/":
            return route.fulfill(body=HTML.read_bytes(), content_type="text/html; charset=utf-8")
        if req.url == ORIGIN + "/api/status":
            return route.fulfill(json=state)
        if req.url == ORIGIN + "/api/history":
            return route.fulfill(json=dict(session=15, points=[], heat=[]))
        assert req.url == ORIGIN + "/api/sensors", req.url
        if req.method == "POST":
            writes.append(req.post_data_json)
            if len(writes) == 1:
                return route.fulfill(status=409, json=dict(ok=False, error="GPIO already in use"))
            modules.append(dict(**writes[-1], state="waiting", at=0, values=[]))
            return route.fulfill(json=dict(ok=True))
        reads.append(state["uptime"])
        if missing:
            return route.fulfill(status=503, body="Unavailable")
        return route.fulfill(json=dict(board="ESP32", session=state["session"], uptime=state["uptime"],
                                       pins=[4, 21, 22, 32], adc=[32, 34], modules=modules))

    page.context.route("**/*", handle)
    page.context.route_web_socket("**/*", lambda ws: ws.send(json.dumps(state)))
    page.goto(ORIGIN + "/#sensors")
    loc = page.locator
    expect(loc("#sensorStart")).to_be_visible()
    expect(loc("#sensorDemo")).to_have_attribute("href", "?demo=1#sensors")
    layout(page)
    page.click('[data-pin="34"]')
    page.click("#sensorUsePin")
    expect(loc("#sensorPin")).to_have_value("34")
    page.select_option("#sensorType", "soil")
    expect(loc("#sensorPin option")).to_have_count(2)
    page.select_option("#sensorPin", "34")
    page.fill("#sensorName", "Basil")
    page.fill("#sensorInterval", "5")
    page.click("#sensorSave")
    expect(loc("#sensorError")).to_have_text("GPIO already in use")
    page.click("#sensorSave")
    expect(loc("#sensorNotice")).to_contain_text("Waiting")
    assert writes[-1] == dict(slot=1, type="soil", name="Basil", pin=34, pin2=0, address=0,
                              interval=5, enabled=True, invert=False)
    m = modules[0]
    m.update(state="ok", at=9500, values=[1234])
    expect(loc("#sensorMetrics")).to_contain_text("1234 raw")
    page.wait_for_timeout(1200)
    expect(loc("#sensorSamples")).to_contain_text("1 sample ·")
    missing = True
    expect(loc("#sensorStatus")).to_contain_text("Retrying")
    expect(loc("#sensorEdit")).to_be_disabled()
    expect(loc("#sensorMetrics")).to_contain_text("1234 raw")
    state["uptime"] = 15000
    m.update(state="error", at=14500, values=[])
    missing = False
    expect(loc("#sensorNotice")).to_contain_text("No reading")
    expect(loc("#sensorMetrics")).to_contain_text("—")
    state.update(session=16, uptime=2000)
    m.update(state="ok", at=1500, values=[2345])
    expect(loc("#sensorMetrics")).to_contain_text("2345 raw")
    expect(loc("#sensorSamples")).to_contain_text("1 sample ·")
    page.click("#sensorPause")
    count = len(reads)
    page.wait_for_timeout(1450)
    assert len(reads) == count
    page.click("#sensorPause")
    expect(loc("#sensorStatus")).to_contain_text("Live")
    page.click('nav a[href="#overview"]')
    expect(loc("#sensors")).to_be_hidden()
    count = len(reads)
    page.wait_for_timeout(1450)
    assert len(reads) == count and len(writes) == 2


def main():
    with sync_playwright() as pw:
        opts = {}
        if os.name == "nt" and not Path(pw.chromium.executable_path).exists():
            opts["channel"] = "msedge"
        browser = pw.chromium.launch(headless=True, **opts)
        errors = []
        for run in (demo, mock):
            context = browser.new_context(accept_downloads=True, service_workers="block")
            page = context.new_page()
            page.set_default_timeout(7000)
            page.on("pageerror", lambda exc: errors.append(str(exc)))
            if run is demo:
                context.route(re.compile("^https?://"), lambda route: (errors.append(route.request.url), route.abort()))
                context.route_web_socket("**/*", lambda ws: (errors.append(ws.url), ws.close()))
            run(page)
            context.close()
            assert not errors, errors[:4]
        browser.close()
    print("Sensor setup, demo, GPIO validation, chart, export, recovery and polling passed.")


if __name__ == "__main__":
    main()
