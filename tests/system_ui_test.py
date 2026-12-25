"""uv run --with playwright tests/system_ui_test.py

Exercise the packaged system monitor offline and with an in-memory ESP32.
All network requests and WebSockets are intercepted. No device is contacted.
"""
import json
import os
from pathlib import Path
import re
import time
from urllib.parse import urlsplit

from playwright.sync_api import expect, sync_playwright


HTML = Path(__file__).resolve().parents[1] / "WiFi Radar.html"
ORIGIN = "http://radar.local"


def check_layout(page):
    page.wait_for_function("document.fonts.status === 'loaded'")
    for width in (320, 390, 570, 711, 831, 1024, 1280):
        page.set_viewport_size({"width": width, "height": 850})
        assert page.evaluate("""() => {
            const panel = document.querySelector('#system');
            return document.documentElement.scrollWidth <= innerWidth + 1 &&
              panel.scrollWidth <= panel.clientWidth + 1 &&
              [...panel.querySelectorAll('article, button')].every(el => {
                const r = el.getBoundingClientRect();
                return r.left >= -1 && r.right <= innerWidth + 1;
              });
        }"""), ("System panel overflow", width)


def download_report(page):
    with page.expect_download() as download:
        page.click("#sysReport")

    def check_keys(obj):
        forbidden = {"session", "ip", "ssid"}.intersection(key.lower() for key in obj)
        assert not forbidden, f"Report contains private fields: {forbidden}"
        return obj

    data = json.loads(download.value.path().read_bytes(), object_hook=check_keys)
    assert isinstance(data["snapshot"], dict)
    assert isinstance(data["history"], list) and data["history"]
    return data


def check_demo(page):
    page.goto(HTML.as_uri() + "#system")
    loc = page.locator
    expect(loc(".pill.demo")).to_be_visible()
    expect(loc("#system")).to_be_visible()
    expect(loc("#sysAverage")).to_have_text(re.compile(r"\d+(?:\.\d+)?%"))
    expect(loc("#sysDie")).to_contain_text(re.compile(r"\d"))
    check_layout(page)
    page.click("#sysPause")
    expect(loc("#sysPause")).to_contain_text(re.compile("resume", re.I))

    def temperature(unit):
        button = loc(f'#sysUnits [data-unit="{unit}"]')
        button.click()
        expect(button).to_have_attribute("aria-pressed", "true")
        return float(re.search(r"-?\d+(?:\.\d+)?", loc("#sysDie").inner_text()).group())

    celsius = temperature("C")
    fahrenheit = temperature("F")
    assert abs(fahrenheit - (celsius * 1.8 + 32)) < 0.2, (celsius, fahrenheit)
    assert temperature("C") == celsius
    page.click("#sysPause")
    expect(loc("#sysPause")).to_contain_text(re.compile("pause", re.I))
    data = download_report(page)
    assert len(data["history"]) > 1, "Missing simulated trace"
    assert any(value is not None for value in data["snapshot"]["cpu"])


def check_mock(page, errors):
    html = HTML.read_bytes()
    started = time.monotonic()
    identity = dict(board="ESP32", version="3.2.0", session=12345)
    requests = []
    phase = "warmup"

    def uptime():
        return 180000 + round((time.monotonic() - started) * 1000)

    def status():
        return dict(**identity, uptime=uptime(), ip="192.0.2.42", ssid="mock-room",
                    state="idle", progress=100, activity=5, bins=[5] * 24, pps=20,
                    rssi=-58, channel=6, quality=98, threshold=38, sensitivity=65,
                    hold=30, presence=False, unstable=False, events=[], hotspot="")

    def system():
        warmup = phase == "warmup"
        cpu = [None, None] if warmup else [20, 10] if phase == "active" else [30, 20]
        if phase == "single":
            cpu = [37]
        return dict(
            **identity, uptime=uptime(), revision=3, cores=len(cpu), mhz=160, idf="v5.5",
            reset="Power on", dieC=None, flashBytes=4194304, configuredBytes=4194304,
            appBytes=1270000, partitionBytes=3000000, psram=None,
            heap=dict(total=310000, free=135000, minimum=100000, largest=80000),
            nvs=dict(used=12, total=630), taskCount=14, windowMs=0 if warmup else 1500,
            cpu=cpu, tasks=[] if warmup else [dict(name="wifi", cpu=12.5)],
        )

    def handle(route):
        req = route.request
        url = urlsplit(req.url)
        if req.method == "GET" and url.scheme == "http" and url.netloc == "radar.local":
            if url.path == "/":
                return route.fulfill(body=html, content_type="text/html; charset=utf-8")
            if url.path == "/api/status":
                return route.fulfill(json=status())
            if url.path == "/api/history":
                return route.fulfill(json=dict(session=identity["session"], points=[], heat=[]))
            if url.path == "/api/system":
                requests.append(phase)
                if phase == "missing":
                    return route.fulfill(status=404, body="No system endpoint")
                return route.fulfill(json=system())
        errors.append(f"Unexpected request {req.method} {req.url}")
        return route.abort()

    def socket(ws):
        if ws.url != "ws://radar.local/ws":
            errors.append(f"Unexpected socket {ws.url}")
            return ws.close()
        ws.send(json.dumps(status()))

    def expect_polling_stopped():
        before = len(requests)
        page.wait_for_timeout(3200)
        assert len(requests) == before, requests

    page.context.route("**/*", handle)
    page.context.route_web_socket("**/*", socket)
    page.goto(ORIGIN + "/#system")
    loc = page.locator
    expect(loc(".pill.online")).to_be_visible()
    expect(loc("#sysFree")).to_contain_text(re.compile(r"\d"))
    assert requests and requests[0] == "warmup"
    for selector in ("#sysDie", "#sysAverage", "#sysCore0", "#sysCore1"):
        expect(loc(selector)).to_have_text("—")

    phase = "active"
    expect(loc("#sysAverage")).to_have_text("15.0%", timeout=8000)
    expect(loc("#sysCore0")).to_contain_text("20")
    expect(loc("#sysCore1")).to_contain_text("10")
    expect(loc("#sysTaskList")).to_contain_text("wifi")
    expect(loc("#sysDie")).to_have_text("—")
    check_layout(page)
    data = download_report(page)
    assert data["snapshot"]["cpu"] == [20, 10] and data["snapshot"]["dieC"] is None

    page.click("#sysPause")
    expect(loc("#sysPause")).to_contain_text(re.compile("resume", re.I))
    expect_polling_stopped()
    phase = "missing"
    page.click("#sysPause")
    expect(loc("#sysStatus")).to_contain_text(re.compile("retry", re.I), timeout=8000)
    assert "missing" in requests
    phase = "recovered"
    expect(loc("#sysAverage")).to_have_text("25.0%", timeout=12000)
    expect(loc("#sysStatus")).not_to_contain_text(re.compile("retry", re.I))
    phase = "single"
    identity.update(board="ESP32-C3", version="3.3.0", session=12346)
    page.reload()
    expect(loc("#sysChip")).to_have_text("ESP32-C3")
    expect(loc("#sysClock")).to_contain_text("1 core · 160 MHz")
    expect(loc("#sysAverage")).to_have_text("37.0%")
    expect(loc("#sysSecond")).to_be_hidden()
    assert download_report(page)["snapshot"]["cpu"] == [37]
    check_layout(page)
    page.evaluate("location.hash='overview'")
    expect(loc("#overview")).to_be_visible()
    expect(loc("#system")).to_be_hidden()
    expect_polling_stopped()


def main():
    errors = []

    def block_request(route):
        errors.append(f"Unexpected demo request {route.request.url}")
        route.abort()

    def block_socket(ws):
        errors.append(f"Unexpected demo socket {ws.url}")
        ws.close()

    with sync_playwright() as pw:
        opts = {}
        if os.name == "nt" and not Path(pw.chromium.executable_path).exists():
            opts["channel"] = "msedge"
        browser = pw.chromium.launch(headless=True, **opts)
        for demo in (True, False):
            context = browser.new_context(accept_downloads=True, service_workers="block")
            page = context.new_page()
            page.on("pageerror", lambda exc: errors.append(str(exc)))
            page.set_default_timeout(6000)
            if demo:
                context.route(re.compile(r"^https?://"), block_request)
                context.route_web_socket("**/*", block_socket)
                check_demo(page)
            else:
                check_mock(page, errors)
            context.close()
            assert not errors, errors[:4]
        browser.close()
    print("System monitor passed offline and mocked diagnostics, report, retry and polling checks.")


if __name__ == "__main__":
    main()
