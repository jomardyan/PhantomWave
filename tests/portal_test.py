"""uv run --with playwright tests/portal_test.py [--screenshots DIRECTORY]

Exercise the packaged dashboard entirely in memory. All HTTP and WebSocket
requests are intercepted, including the AP address and unexpected URLs.
"""
from argparse import ArgumentParser
import json
import os
from pathlib import Path
import re
from urllib.parse import urlsplit

from playwright.sync_api import expect, sync_playwright


ROOT = Path(__file__).resolve().parents[1]
AP = "http://192.168.4.1/"
AP_NAME = "Lolisoft Radar-A1B2"
LAN_IP = "192.168.1.47"
TRICKY_SSID = "x</option><img id=bad src=x>"
KEY = "test-only-79b3"


def main():
    parser = ArgumentParser()
    parser.add_argument("--screenshots", type=Path)
    args = parser.parse_args()
    html = (ROOT / "WiFi Radar.html").read_bytes()
    errors, posts = [], []
    phase = "ready"

    def handle(route):
        nonlocal phase
        req = route.request
        url = urlsplit(req.url)
        if KEY in req.url or KEY in repr(req.headers):
            errors.append("Password in request URL or headers")
        endpoint = req.method, url.path
        if url.scheme != "http" or url.netloc != "192.168.4.1":
            errors.append("Unexpected request outside the setup AP")
        elif endpoint == ("GET", "/"):
            return route.fulfill(body=html, content_type="text/html; charset=utf-8")
        elif endpoint == ("GET", "/api/setup/status"):
            return route.fulfill(json={
                "active": True, "ssid": AP_NAME, "state": phase,
                "ip": LAN_IP if phase == "connected" else "",
            })
        elif endpoint == ("GET", "/api/setup/scan"):
            return route.fulfill(json={"networks": [
                {"ssid": "Office", "rssi": -61, "secure": True},
                {"ssid": TRICKY_SSID, "rssi": -68, "secure": True},
            ]})
        elif endpoint == ("POST", "/api/setup/wifi"):
            posts.append(req.post_data_json)
            phase = "connecting"
            return route.fulfill(json={"ok": True})
        else:
            errors.append(f"Unexpected portal request {endpoint!r}")
        route.abort()

    def reject_socket(ws):
        errors.append("Setup unexpectedly started a live telemetry socket")
        ws.close()

    with sync_playwright() as pw:
        opts = {}
        if os.name == "nt" and not Path(pw.chromium.executable_path).exists():
            opts["channel"] = "msedge"
        browser = pw.chromium.launch(headless=True, **opts)
        context = browser.new_context(
            viewport={"width": 390, "height": 844}, has_touch=True,
            is_mobile=True, service_workers="block",
        )
        context.route("**/*", handle)
        context.route_web_socket("**/*", reject_socket)
        page = context.new_page()
        page.set_default_timeout(6500)
        page.on("pageerror", lambda exc: errors.append(str(exc)))
        page.on("console", lambda msg: errors.append("Password in console") if KEY in msg.text else None)

        def verify_portal():
            assert page.locator("#portal").is_visible()
            assert not page.locator("#overview:visible, #rate:visible, .pill.demo:visible").count()
            assert not re.search(r"\bdemo\b|simulated data", page.inner_text("body"), re.I)
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
            assert KEY not in page.evaluate("JSON.stringify([localStorage, sessionStorage])")
            assert KEY not in json.dumps(context.storage_state(indexed_db=True))
            assert not errors, errors

        page.goto(AP)
        expect(page.locator("#apLabel")).to_contain_text(AP_NAME)
        options = page.locator("#network option")
        expect(options.filter(has_text=TRICKY_SSID)).to_have_count(1)
        assert not page.locator("#bad").count()
        page.wait_for_function("document.fonts.status === 'loaded'")
        for width in (390, 320):
            page.set_viewport_size({"width": width, "height": 844})
            verify_portal()
        page.tap("#portal .tipButton")
        page.tap("#tipOpen")
        expect(page.locator("#guideTitle")).to_contain_text("Wi-Fi")
        expect(page.locator("#guideGo")).to_be_hidden()
        page.tap("#guideClose")
        expect(page.locator("#quickHelp")).to_be_hidden()
        verify_portal()

        network = page.locator("#network")
        network.select_option(value="manual")
        expect(page.locator("#manualName")).to_be_visible()
        page.fill("#manualName", "My hidden network")
        verify_portal()
        office = options.filter(has_text="Office").first
        network.select_option(value=office.evaluate("(o) => o.value"))
        expect(page.locator("#manualName")).to_be_hidden()
        key, submit = page.locator("#wifiKey"), page.locator("#joinWifi")
        expect(key).to_have_attribute("type", "password")
        if args.screenshots:
            args.screenshots.mkdir(exist_ok=True, parents=True)
            page.set_viewport_size({"width": 390, "height": 844})
            page.screenshot(path=args.screenshots / "portal.png", full_page=True)
            page.set_viewport_size({"width": 320, "height": 844})

        for attempt, outcome in enumerate(("failed", "connected"), 1):
            key.fill(KEY)
            with page.expect_response("**/api/setup/wifi"):
                submit.click()
            assert posts == [{"ssid": "Office", "password": KEY}] * attempt
            expect(submit).to_be_disabled()
            verify_portal()
            phase = outcome
            if outcome == "failed":
                expect(page.locator("#joinStatus")).to_contain_text(
                    re.compile(r"couldn.t|failed|try again|check|unable", re.I), timeout=10000,
                )
                expect(submit).to_be_enabled()
                expect(page.locator("#openLive")).to_be_hidden()
            else:
                link = page.locator("#openLive")
                expect(link).to_be_visible(timeout=10000)
                assert link.evaluate("(a) => a.href") == f"http://{LAN_IP}/"
                expect(key).to_have_value("")
            verify_portal()

        browser.close()
        print("Portal checks passed. All requests were mocked.")


if __name__ == "__main__":
    main()
