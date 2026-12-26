"""Capture the GitHub screenshots from the packed demo and simulated setup portal.

Run uv run --with playwright tools/screenshots.py from the repository root.
No board access, LAN addresses or user credentials are needed.
"""
from datetime import datetime, timedelta, timezone
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile

from playwright.sync_api import expect, sync_playwright


ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"
START = datetime(2026, 1, 1, 14, 32, 18, tzinfo=timezone.utc)


def capture(out):
    with sync_playwright() as pw:
        opts = {}
        if os.name == "nt" and not Path(pw.chromium.executable_path).exists():
            opts["channel"] = "msedge"
        browser = pw.chromium.launch(headless=True, **opts)
        page = browser.new_page(viewport={"width": 1392, "height": 758},
                                timezone_id="UTC", locale="en-GB", color_scheme="light")
        page.set_default_timeout(7000)
        page.route("http://**/*", lambda route: route.abort())
        page.route("https://**/*", lambda route: route.abort())
        errors = []
        page.on("pageerror", lambda exc: errors.append(str(exc)))
        page.clock.set_fixed_time(START)
        page.goto((ROOT / "WiFi Radar.html").as_uri())
        expect(page.locator(".pill.demo")).to_be_visible()
        page.wait_for_function("document.fonts.status === 'loaded'")
        page.wait_for_timeout(350)

        def screen(name, last, first="header", padding=16):
            top = page.locator(first).bounding_box()
            bottom = page.locator(last).bounding_box()
            start = max(0, round(top["y"]) - padding)
            end = round(bottom["y"] + bottom["height"]) + padding
            page.screenshot(path=out / name, animations="disabled", clip={
                "x": 0, "y": start, "width": page.viewport_size["width"], "height": end - start,
            })

        screen("dashboard.png", "#overview .monitor")
        page.set_viewport_size({"width": 1392, "height": 1250})
        page.click("#help")
        expect(page.locator("#guide")).to_be_visible()
        page.mouse.move(0, 0)
        page.locator("#guide").screenshot(path=out / "field-guide.png", animations="disabled")
        page.click("#guideClose")
        for mode, name in (("heat", "wifi-csi-heatmap"), ("map", "esp32-router-placement")):
            page.locator(f'[data-view="{mode}"]').click()
            expect(page.locator("#" + mode)).to_be_visible()
            page.mouse.move(0, 0)
            page.locator(".field").screenshot(path=out / f"{name}.png", animations="disabled")

        page.emulate_media(color_scheme="dark")
        page.set_viewport_size({"width": 390, "height": 1030})
        page.locator('[data-view="radar"]').click()
        page.mouse.move(0, 0)
        screen("mobile-motion-dashboard.png", ".field", padding=14)

        page.emulate_media(color_scheme="light")
        page.set_viewport_size({"width": 1392, "height": 1030})
        page.click('nav a[href="#lab"]')
        page.mouse.move(0, 0)
        page.wait_for_timeout(300)
        page.screenshot(path=out / "signal-lab.png", full_page=True, animations="disabled")
        page.click('[href="#lab/replay"]')
        expect(page.locator("#playClip")).to_be_enabled()
        page.wait_for_timeout(750)
        page.screenshot(path=out / "ghost-replay.png", full_page=True, animations="disabled")
        page.select_option("#labSwitch", "painting")
        expect(page.locator("#lab-painting")).to_be_visible()
        page.wait_for_timeout(450)
        page.screenshot(path=out / "light-painting.png", full_page=True, animations="disabled")
        page.click('nav a[href="#system"]')
        expect(page.locator("#sysReport")).to_be_enabled()
        page.mouse.move(0, 0)
        page.screenshot(path=out / "system.png", full_page=True, animations="disabled")
        page.click('nav a[href="#sensors"]')
        expect(page.locator("#sensorExport")).to_be_enabled()
        page.mouse.move(0, 0)
        page.screenshot(path=out / "sensors.png", full_page=True, animations="disabled")
        page.set_viewport_size({"width": 1190, "height": 1300})
        page.click('nav a[href="#events"]')
        page.mouse.move(0, 0)
        screen("motion-event-log.png", "#eventRows .event:nth-child(4)", padding=0)
        page.click('nav a[href="#settings"]')
        page.mouse.move(0, 0)
        screen("esp32-s3-rgb-led.png", ".diagnostics", "#ledForm")
        page.click('nav a[href="#training"]')
        page.click("#trainHuman")
        page.mouse.move(0, 0)
        page.clock.set_fixed_time(START + timedelta(seconds=7))
        expect(page.locator("#trainTitle")).to_have_text("Recording a walk")
        screen("motion-training.png", ".trainingCards")
        browser.close()
        if errors:
            raise RuntimeError(errors)


if __name__ == "__main__":
    subprocess.run([sys.executable, "tools/pack.py"], cwd=ROOT, check=True)
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder)
        capture(out)
        subprocess.run([sys.executable, "tests/portal_test.py", "--screenshots", folder],
                       cwd=ROOT, check=True)
        for name in ("dashboard", "wifi-csi-heatmap", "esp32-router-placement", "mobile-motion-dashboard",
                     "motion-event-log", "esp32-s3-rgb-led", "motion-training", "wifi-setup",
                     "signal-lab", "ghost-replay", "light-painting", "field-guide", "system", "sensors"):
            source = "portal" if name == "wifi-setup" else name
            shutil.copyfile(out / f"{source}.png", DOCS / f"{name}.png")
            print(name)
