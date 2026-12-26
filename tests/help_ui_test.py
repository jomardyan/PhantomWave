"""uv run --with playwright tests/help_ui_test.py [--live http://DEVICE/]

All controls in this check are read-only, even on live hardware.
"""
import argparse
from pathlib import Path
import os

from playwright.sync_api import expect, sync_playwright


ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("--live")
args = parser.parse_args()
errors = []


def check_page(page, url, touch=False):
    page.set_default_timeout(6000)
    page.on("pageerror", lambda exc: errors.append(str(exc)))
    page.on("request", lambda r: errors.append(r.method + " " + r.url)
            if r.method != "GET" or (not args.live and not r.url.startswith(("file:", "data:"))) else None)
    page.goto(url)
    loc = page.locator
    expect(loc(".pill.online" if args.live else ".pill.demo")).to_be_visible()
    page.wait_for_function("document.fonts.status === 'loaded'")
    tip, floater, modal = loc(".cap .tipButton"), loc("#quickHelp"), loc("#guide")
    query = loc("#guideSearch")
    topics = loc("#guideTopics button")

    def fit(selector):
        assert page.evaluate("""selector => {
            const el = document.querySelector(selector);
            const r = el.getBoundingClientRect();
            return r.x >= -1 && r.right <= innerWidth+1 && el.scrollWidth <= el.clientWidth+1
              && document.documentElement.scrollWidth <= innerWidth+1;
        }""", selector), (selector, page.viewport_size)

    def verify_guide(title):
        expect(modal).to_be_visible()
        expect(loc("#guideTitle")).to_have_text(title)
        fit("#guide")
        fit("#guidePage")

    if touch:
        for width in (320, 390):
            page.set_viewport_size({"width": width, "height": 805})
            expect(loc("#help")).to_be_visible()
            tip.tap()
            expect(floater).to_be_visible()
            fit("#quickHelp")
            loc("#tipOpen").tap()
            verify_guide("Your first motion test")
            loc("#guideBrowse").tap()
            expect(topics).to_have_count(22)
            loc('[data-topic="gestures"]').tap()
            verify_guide("Gesture control")
            query.tap()
            query.fill("wifi sculpture")
            loc('[data-topic="sculpture"]').tap()
            verify_guide("Wi-Fi Sculpture")
            loc("#guideClose").tap()
            expect(floater).to_be_hidden()
            expect(modal).to_be_hidden()
            loc(".metric.purple .tipButton").tap()
            fit("#quickHelp")
            loc("#tipClose").tap()
            expect(floater).to_be_hidden()
        page.close()
        return

    tip.hover()
    expect(floater).to_be_visible()
    expect(loc("#tipBody")).to_contain_text("24 frequency bands")
    page.mouse.move(0, 0)
    expect(floater).to_be_hidden()
    page.keyboard.press("Tab")
    tip.focus()
    expect(floater).to_be_visible()
    page.keyboard.press("Enter")
    expect(loc("#tipOpen")).to_be_focused()
    page.keyboard.press("Enter")
    verify_guide("Your first motion test")
    page.keyboard.press("Escape")
    expect(modal).to_be_hidden()
    expect(floater).to_be_hidden()
    expect(tip).to_be_focused()

    page.click("[data-view=heat]")
    tip.click()
    expect(loc("#tipBody")).to_contain_text("heatmap")
    page.keyboard.press("Escape")
    expect(floater).to_be_hidden()
    page.keyboard.press("?")
    verify_guide("Your first motion test")
    expect(topics).to_have_count(22)
    query.fill("<no such article>")
    expect(topics).to_have_count(0)
    expect(loc(".guideEmpty")).to_be_visible()
    query.fill("gPiO48")
    query.press("Enter")
    verify_guide("Read the Heatmap LED")
    query.fill("BME280")
    query.press("Enter")
    verify_guide("Connect sensors and configure GPIO")
    query.fill("Ghost Replay")
    query.press("ArrowDown")
    expect(topics.first).to_be_focused()
    page.keyboard.press("Enter")
    verify_guide("Ghost Replay")
    page.click("#guideGo")
    expect(loc("#lab-replay")).to_be_visible()
    page.click("#help")
    verify_guide("Ghost Replay")
    expect(topics.first).to_have_attribute("data-topic", "replay")
    page.click("#guideClose")
    # Ensure newly mounted Lab controls get exactly one tip, even after revisiting.
    for route in ["lab", "lab/micro", "settings", "lab", "events", "training", "wifi", "sensors", "overview"]:
        page.evaluate("key=>location.hash=key", route)
        page.wait_for_selector("#" + route.replace("/", "-") + ":visible")
        page.click("#help")
        article = route.split("/")[-1]
        expect(topics.first).to_have_attribute("data-topic", article)
        expect(loc("#guideSteps h4").first).to_be_visible()
        page.click("#guideClose")
    issues = page.evaluate("""() => RadarTips.filter(([selector,title,copy,id])=>{
        const nodes=document.querySelectorAll(selector);
        return nodes.length!==1 || nodes[0].querySelectorAll('button.tipButton').length!==1
            || !RadarGuide.some(article=>article.id===id) || !title || !copy;
    })""")
    assert not issues, issues
    expect(loc("#overview .tipButton").first).to_be_visible()
    page.close()


with sync_playwright() as pw:
    opts = {}
    if os.name == 'nt' and not Path(pw.chromium.executable_path).exists():
        opts['channel'] = 'msedge'
    browser = pw.chromium.launch(headless=True, **opts)
    for touch in (False, True):
        screen = {"width": 390 if touch else 1280, "height": 850}
        page = browser.new_page(viewport=screen, has_touch=touch, is_mobile=touch)
        check_page(page, args.live or (ROOT / 'WiFi Radar.html').as_uri(), touch)
        assert not errors, errors[:4]
    browser.close()
    print("Guide navigation, search, contextual tips, keyboard and touch passed. No writes.")
