"""uv run --with playwright tests/dashboard_test.py [--screenshots DIRECTORY] [--live http://DEVICE/]"""
from argparse import ArgumentParser
import os
from pathlib import Path
from playwright.sync_api import sync_playwright

root = Path(__file__).resolve().parents[1]
parser = ArgumentParser()
parser.add_argument("--screenshots", type=Path)
parser.add_argument("--live")
args = parser.parse_args()
if args.screenshots:
    args.screenshots.mkdir(exist_ok=True, parents=True)

def capture(name):
    if args.screenshots:
        page.screenshot(path=args.screenshots / (name + ".png"), full_page=True)

with sync_playwright() as pw:
    opts = {}
    if os.name == 'nt' and not Path(pw.chromium.executable_path).exists():
        opts['channel'] = 'msedge'
    browser = pw.chromium.launch(headless=True, **opts)
    page = browser.new_page(viewport={"width": 1440, "height": 950}, accept_downloads=True)
    page.set_default_timeout(5000)
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.goto((root / "WiFi Radar.html").as_uri())
    page.wait_for_selector(".pill.demo")
    page.wait_for_function("document.fonts.status === 'loaded'")
    assert page.locator("#rate").inner_text() != '—'
    capture("preview")
    for mode in ["heat", "map", "radar"]:
        page.locator('[data-view="'+mode+'"]').click()
        assert page.locator("#"+mode).is_visible()
        if mode == "map":
            page.locator("#routerPos").press("ArrowRight")
            assert page.locator("#path").get_attribute("x1") == '63'
        capture(mode)
        if mode == "heat":
            page.locator("#waterfall").hover(position={"x": 250, "y": 45})
            assert page.inner_text("#heatReadout").startswith("Band ")
            page.locator("#room").hover()
    page.locator('[data-range="300"]').click()
    assert 0 < int(page.inner_text("#chartAvg")) <= int(page.inner_text("#chartPeak")) <= 100
    page.locator("#trace").press("Home")
    first = page.inner_text("#tooltip")
    assert "/ 100" in first
    page.locator("#trace").press("End")
    assert first != page.inner_text("#tooltip")
    page.locator("#trace").press("Escape")
    assert page.locator("#tooltip").is_hidden()
    page.locator("#editRoom").click()
    page.fill("#roomName", "Office <test>")
    page.click("#confirm")
    assert page.inner_text("#room") == "Office <test>"
    page.click("nav a[href='#settings']")
    # Hash navigation reveals the slider asynchronously. A hidden input cannot take focus.
    page.locator("#sense").wait_for(state="visible")
    page.locator("#sense").press("ArrowRight")
    page.click("#save")
    page.reload()
    page.wait_for_selector("#sense")
    assert page.locator("#sense").input_value() == "66"
    page.click("nav a[href='#events']")
    page.select_option("#filter","motion")
    assert page.locator("#eventRows .event").count()>0
    with page.expect_download() as file:
        page.click("#export")
    assert ",motion," in file.value.path().read_text()
    page.click("nav a[href='#overview']")
    for width in [1024, 820, 390, 320]:
        page.set_viewport_size({"width":width, "height":860})
        page.wait_for_timeout(125)
        assert page.evaluate("document.body.scrollWidth <= innerWidth"),width
        if width==390: capture("phone")
    page.click("#calibrate")
    page.click("#confirm")
    page.wait_for_function("document.querySelector('#motion').textContent.startsWith('Calibrating')")
    assert page.locator("#calibrate").is_disabled()
    if args.live:
        page.set_viewport_size({"width":1440,"height":920})
        page.goto(args.live)
        page.wait_for_selector(".pill.online")
        assert "Demo" not in page.inner_text("#linkStatus")
        page.click("nav a[href='#settings']")
        page.wait_for_function("document.querySelector('#deviceData').textContent.includes('WebSocket')")
        page.click("nav a[href='#overview']")
        page.wait_for_timeout(3300)
        capture("live")
        page.set_viewport_size({"width":390, "height":844})
        page.click('[data-view="heat"]')
        page.wait_for_selector("#waterfall")
        capture("live-heat")
        page.click("nav a[href='#settings']")
        if page.inner_text("#board") == "ESP32-S3":
            page.wait_for_selector("#ledForm")
            assert page.locator("#liveBands i").count() == 24
            capture("live-settings")
        page.click("nav a[href='#training']")
        page.wait_for_selector("#trainingRing")
        assert page.evaluate("document.body.scrollWidth <= innerWidth")
        capture("live-training")
    assert not errors,errors
    browser.close()
    print("Dashboard checks passed.")
