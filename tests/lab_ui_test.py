"""uv run --with playwright tests/lab_ui_test.py [--screenshots DIR] [--live http://DEVICE/]
Live checks only navigate and read. All writes happen in the isolated demo.
"""
import argparse
import os
from pathlib import Path
from playwright.sync_api import sync_playwright, expect

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("--screenshots", type=Path)
parser.add_argument("--live")
args = parser.parse_args()
if args.screenshots:
    args.screenshots.mkdir(exist_ok=True, parents=True)

def capture(name):
    if args.screenshots:
        page.screenshot(path=args.screenshots / (name + ".png"), full_page=True, animations="disabled")

def check_width(name):
    assert page.evaluate("document.body.scrollWidth <= innerWidth+1"), (name, page.viewport_size)
    assert not errors, errors[:2]

def navigate(name):
    page.select_option("#labSwitch", name)
    expect(page.locator("#lab-" + name)).to_be_visible()
    page.mouse.move(0, 0)
    page.wait_for_timeout(240)
    check_width(name)

with sync_playwright() as pw:
    opts = {}
    if os.name == 'nt' and not Path(pw.chromium.executable_path).exists():
        opts['channel'] = 'msedge'
    browser = pw.chromium.launch(headless=True, **opts)
    page = browser.new_page(viewport={"width": 1392, "height": 1030}, accept_downloads=True)
    page.set_default_timeout(6000)
    errors = []
    writes = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.on("request", lambda r: writes.append(r.url) if r.method == 'POST' else None)
    page.goto((root / "WiFi Radar.html").as_uri())
    page.click('nav a[href="#lab"]')
    page.wait_for_timeout(400)
    check_width("hub")
    expect(page.locator(".labDoor")).to_have_count(10)
    capture("signal-lab")
    page.click('[href="#lab/replay"]')
    expect(page.locator("#playClip")).to_be_enabled()
    page.wait_for_timeout(850)
    check_width("replay")
    capture("ghost-replay")
    page.click("#saveClip")
    page.select_option("#clipLength","10")
    page.click("#takeClip")
    assert float(page.locator("#replaySlider").get_attribute("max")) <= 10000
    page.select_option("#clipB", index=1)
    expect(page.locator("#replayNote")).to_contain_text("violet")
    page.select_option("#clipSpeed", ".25")
    page.click("#playClip")
    page.wait_for_timeout(800)
    page.click("#playClip")
    assert 20 < float(page.input_value("#replaySlider")) < 2500
    page.click("#saveClip")
    assert page.locator("#clipA option").count()==3
    navigate("dna")
    page.fill("#dnaName","Test <walk>")
    page.click("#saveDna")
    expect(page.locator("#dnaMatch")).to_contain_text("similarity")
    assert page.locator("#dnaLibrary option").first.inner_text() == "Test <walk>"
    capture("dna")
    page.select_option("#dnaEvent",index=3)
    navigate("stealth")
    page.select_option("#gameLevel","3")
    page.click("#startGame")
    expect(page.locator("#startGame")).to_have_text("Stop round")
    capture("stealth")
    page.click("#startGame")
    expect(page.locator("#gameResult")).to_contain_text("stopped")
    for mode in ("gestures","memory","micro","mapping","noise","sculpture","painting"):
        navigate(mode)
        if mode in ("sculpture","painting"):
            page.wait_for_timeout(700)
            capture("light-painting" if mode=="painting" else mode)
    page.reload()
    expect(page.locator("#lab-painting")).to_be_visible()
    navigate("replay")
    assert page.locator("#clipA option").count()==3
    page.select_option("#clipA", index=1)
    page.click("#deleteClip")
    page.click("#confirm")
    expect(page.locator("#clipA option")).to_have_count(2)
    navigate("dna")
    expect(page.locator("#dnaLibrary option").first).to_have_text("Test <walk>")
    for size in (1024, 831, 390, 320):
        page.set_viewport_size({"width":size, "height":820})
        page.click("#labBack")
        expect(page.locator("#labGallery")).to_be_visible()
        check_width("gallery")
        if size == 390:
            capture("lab-phone")
        page.click('[href="#lab/replay"]')
        page.wait_for_timeout(240)
        check_width("replay")
        if size==390:
            capture("replay-phone")
        for mode in ("dna","stealth","gestures","noise","memory","mapping","micro","sculpture","painting"):
            navigate(mode)
    if args.live:
        page.set_viewport_size({"width":390, "height":844})
        page.goto(args.live.rstrip("/")+"/#lab")
        expect(page.locator(".pill.online")).to_be_visible()
        page.click('[href="#lab/replay"]')
        expect(page.locator("#playClip")).to_be_enabled()
        page.click("#playClip")
        for mode in ("dna","stealth","gestures","noise","memory","mapping","micro","sculpture","painting"):
            navigate(mode)
        expect(page.locator(".pill.online")).to_be_visible()
    assert not errors, errors[:5]
    assert not writes, writes
    browser.close()
    print("Signal Lab passed. No device writes.")
