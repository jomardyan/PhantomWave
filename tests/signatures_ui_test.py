"""uv run --with playwright tests/signatures_ui_test.py

Exercise the packed Signal Lab demo. The test never opens a device connection.
"""
import argparse
import os
from pathlib import Path

from playwright.sync_api import expect, sync_playwright


ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--screenshots", type=Path)
    args = parser.parse_args()
    errors = []
    with sync_playwright() as pw:
        opts = {}
        if os.name == "nt" and not Path(pw.chromium.executable_path).exists():
            opts["channel"] = "msedge"
        browser = pw.chromium.launch(headless=True, **opts)
        page = browser.new_page(viewport={"width": 1260, "height": 900})
        page.set_default_timeout(6500)
        page.on("pageerror", lambda exc: errors.append(str(exc)))

        def unexpected(route):
            errors.append("Unexpected request " + route.request.url)
            route.abort()

        page.route("http://**/*", unexpected)
        page.route("https://**/*", unexpected)
        page.route_web_socket("**/*", lambda ws: errors.append("Unexpected WebSocket " + ws.url))
        page.clock.install()
        page.goto((ROOT / "WiFi Radar.html").as_uri() + "#lab/gestures")
        find = page.locator
        expect(find(".pill.demo")).to_be_visible()
        expect(find("#sigRecord2")).to_be_enabled()
        visible = ".sigRoot:visible "

        def capture(name):
            assert page.evaluate("document.body.scrollWidth <= innerWidth"), name
            assert not errors, errors
            if args.screenshots:
                args.screenshots.mkdir(exist_ok=True, parents=True)
                page.screenshot(path=args.screenshots / f"signatures-{name}.png", full_page=True)

        def switch(name):
            page.evaluate("name => {location.hash = 'lab/' + name}", name)

        capture("gestures")
        expect(find("#sigName1")).to_have_value("Double wave")
        page.fill("#sigName2", "<invalid>")
        page.click("#sigRecord2")
        expect(find("#toast")).to_contain_text("20 letters")
        page.fill("#sigName2", "Double wave")
        page.click("#sigRecord2")
        expect(find("#toast")).to_contain_text("different name")
        page.fill("#sigName2", "Slow-1")
        page.click("#sigRecord2")
        expect(find(visible + ".sigCancel")).to_be_visible()
        expect(find("#sigRecord1")).to_be_disabled()
        expect(find("#sigClear1")).to_be_disabled()
        page.clock.fast_forward(3500)
        expect(find(visible + ".sigTitle")).to_contain_text("Recording")
        capture("recording")
        page.clock.fast_forward(8300)
        expect(find("#sigClear2")).to_be_enabled()
        expect(find("#sigName2")).not_to_be_editable()
        expect(find("#sigName2")).to_have_value("Slow-1")
        for _ in range(2):
            page.click("#sigRecord2")
            expect(find(visible + ".sigCancel")).to_be_visible()
            page.clock.fast_forward(11500)
            expect(find(visible + ".sigCancel")).to_be_hidden()
        expect(find(".sigSlot").nth(1).locator("small")).to_have_text("Ready")
        page.click("#sigClear2")
        page.click("#cancel")
        expect(find("#sigClear2")).to_be_enabled()
        page.click("#sigClear2")
        page.click("#confirm")
        expect(find("#sigName2")).to_be_editable()
        switch("noise")
        expect(find("#sigRecord5")).to_be_visible()
        expect(find("#sigName4")).to_have_value("Fan oscillation")
        for width in (960, 390, 320):
            page.set_viewport_size({"width": width, "height": 850})
            capture(f"noise-{width}")
        page.fill("#sigName5", "Blinds")
        page.click("#sigRecord5")
        expect(find(visible + ".sigCancel")).to_be_visible()
        page.click(visible + ".sigCancel")
        expect(find("#sigName5")).to_be_editable()
        expect(find("#sigClear5")).to_be_disabled()
        page.click("#sigRecord5")
        expect(find(visible + ".sigCancel")).to_be_visible()
        page.clock.fast_forward(11500)
        expect(find("#sigClear5")).to_be_enabled()
        expect(find("#sigName5")).to_have_value("Blinds")
        switch("gestures")
        expect(find("#sigRecord2")).to_be_visible()
        capture("gestures-mobile")
        assert not errors, errors
        browser.close()
    print("Gesture and environmental learning UI checks passed offline.")


if __name__ == "__main__":
    main()
