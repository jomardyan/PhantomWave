"""uv run --with playwright tests/appearance_test.py (offline, no device required)."""
import os
from pathlib import Path

from playwright.sync_api import expect, sync_playwright


ROOT = Path(__file__).resolve().parents[1]
URL = (ROOT / "dashboard/index.html").as_uri()
errors = []


def check_palettes(page):
    # Primary text, chart labels, status colors and button text in all six palettes.
    def luminance(color):
        channels = [int(color[i:i + 2], 16) / 255 for i in (1, 3, 5)]
        r, g, b = [v / 12.92 if v <= .04045 else ((v + .055) / 1.055) ** 2.4 for v in channels]
        return .2126 * r + .7152 * g + .0722 * b

    page.click("#appearanceButton")
    for mode in ("light", "dark"):
        page.check(f'input[name=theme][value={mode}]')
        for level in ("low", "standard", "high"):
            page.check(f'input[name=contrast][value={level}]')
            inks = ("text", "muted", "pale", "green", "amber", "cool", "purple", "red")
            names = (*inks, "panel", "bg", "on-accent")
            colors = page.evaluate("names => Object.fromEntries(names.map(n => [n,themeColor(n)]))", names)
            pairs = [(ink, bg) for ink in inks for bg in ("panel", "bg")]
            for fg, bg in pairs + [("on-accent", "green")]:
                lo, hi = sorted((luminance(colors[fg]), luminance(colors[bg])))
                ratio = (hi + .05) / (lo + .05)
                assert ratio >= 4.5, (mode, level, fg, bg, ratio)
    page.keyboard.press("Escape")


def check_sensing_views(page, mobile):
    # A theme change must repaint the canvas even if no animation frame runs.
    page.emulate_media(reduced_motion="reduce")

    def select(mode, level="standard"):
        page.click("#appearanceButton")
        page.check(f'input[name=theme][value={mode}]')
        page.check(f'input[name=contrast][value={level}]')
        page.keyboard.press("Escape")

    def brightness(selector, rows):
        return page.locator(selector).evaluate("""(canvas, rows) => {
          const ctx = canvas.getContext('2d');
          return rows.map(y => {
            const [r,g,b,a] = ctx.getImageData(canvas.width/2, y*canvas.height, 1, 1).data;
            if (a < 180) throw Error('Expected a visible chart mark');
            return .2126*r + .7152*g + .0722*b;
          });
        }""", rows)

    # The radar hub should stand out against both the light and dark cards.
    select("dark")
    dark_hub, = brightness("#radar", [.5])
    select("light")
    light_hub, = brightness("#radar", [.5])
    assert light_hub < 128 < dark_hub, (light_hub, dark_hub)
    dial = page.locator("#radar")
    bounds = dial.bounding_box()
    right = {"x": bounds["width"]/2 + 80, "y": bounds["height"]/2}
    if mobile:
        dial.tap(position=right)
    else:
        dial.click(position=right)
    expect(page.locator("#bandReadout")).to_be_visible()
    expect(page.locator("#bandNumber")).to_have_text("Band 7")
    expect(page.locator("#bandValue")).to_contain_text("/100")
    if not mobile:
        dial.press("ArrowRight")
        expect(page.locator("#bandNumber")).to_have_text("Band 8")
        dial.press("Escape")
        expect(page.locator("#bandReadout")).to_be_hidden()

    # Give every historical sample the same three groups of band readings.
    # The sample under the cursor can advance without changing the expected score.
    page.evaluate("""() => {
      const bands = Array.from({length:24}, (_,i) => Math.floor(i / 8) * 50);
      for (const sample of historyData) sample.b = bands;
    }""")
    page.click('[data-view="heat"]')
    expect(page.locator("#bandReadout")).to_be_hidden()
    legend = page.locator("#heat .caption em")
    select("dark")
    expect(page.locator("#heat .bandAxis")).to_be_hidden()
    dark_scale = legend.evaluate("el => getComputedStyle(el).backgroundImage")
    for level in ("low", "standard", "high"):
        select("light", level)
        scale = legend.evaluate("el => getComputedStyle(el).backgroundImage")
        assert scale != "none" and scale != dark_scale, (level, scale)
        low, mid, high = brightness("#waterfall", [4.5 / 24, 12.5 / 24, 20.5 / 24])
        assert low > mid > high and low - high > 80, (level, low, mid, high)
    expect(page.locator("#heat .bandAxis")).to_be_visible()
    expect(page.locator("#heat .timeAxis")).to_be_visible()
    plot = page.locator("#waterfall")
    box = plot.bounding_box()
    point = {"x": box["width"] / 2, "y": box["height"] * 12.5 / 24}
    reading = page.locator("#heatReadout")
    if mobile:
        plot.tap(position=point)
        expect(reading).to_contain_text("Band 13 · 50/100")
    else:
        plot.hover(position=point)
        expect(reading).to_contain_text("Band 13 · 50/100")
        plot.click(position=point)
        plot.press("ArrowDown")
        expect(reading).to_contain_text("Band 14 · 50/100")
        plot.press("ArrowLeft")
        expect(reading).to_contain_text("−31s")
        plot.press("Escape")
        expect(reading).not_to_contain_text("Band 14")
    assert page.locator("#heat").evaluate("el => el.scrollWidth <= el.clientWidth")
    page.click('[data-view="radar"]')
    expect(page.locator("#radar")).to_be_visible()


def check(page, mobile):
    page.set_default_timeout(4000)
    page.on("pageerror", lambda exc: errors.append(str(exc)))
    if mobile:
        # A blocked storage API must leave all controls usable for this visit.
        page.add_init_script("""Object.defineProperty(window, 'localStorage', {
          get() { throw new DOMException('Storage blocked', 'SecurityError') }
        })""")
    page.goto(URL)
    page.wait_for_function("document.fonts.status === 'loaded'")
    root = page.locator("html")
    button = page.get_by_role("button", name="Appearance", exact=True)
    panel = page.get_by_role("dialog", name="Appearance", exact=True)
    light = page.get_by_role("radio", name="Light")
    dark = page.get_by_role("radio", name="Dark")
    system = page.get_by_role("radio", name="System")
    high = page.get_by_role("radio", name="High")
    expect(root).to_have_attribute("data-theme", "light")
    expect(root).to_have_attribute("data-contrast", "standard")
    expect(button).to_have_attribute("aria-expanded", "false")
    expect(button.locator("svg")).to_be_visible()
    button.tap() if mobile else button.press("Enter")
    expect(button).to_have_attribute("aria-expanded", "true")
    expect(panel).to_be_visible()
    expect(system).to_be_checked()
    expect(system).to_be_focused()
    expect(page.get_by_role("radio", name="Standard")).to_be_checked()
    assert panel.evaluate("""p => {
      const r=p.getBoundingClientRect();
      return r.left>=0 && r.right<=innerWidth && p.scrollWidth<=p.clientWidth;
    }""")
    if mobile:
        dark.tap()
        high.tap()
        expect(root).to_have_attribute("data-theme", "dark")
        expect(root).to_have_attribute("data-contrast", "high")
        assert panel.locator("input").evaluate_all(
            "inputs => inputs.every(i => i.offsetHeight >= 48 && i.offsetWidth >= 48)")
        page.get_by_role("button", name="Close appearance").tap()
        expect(panel).to_be_hidden()
        return

    page.evaluate("""() => {
      window.appearanceEvents = [];
      addEventListener('radarappearance', e => appearanceEvents.push(e.detail));
      addEventListener('resize', () => appearanceEvents.push('resize'));
    }""")
    page.emulate_media(color_scheme="dark")
    expect(root).to_have_attribute("data-theme", "dark")
    expect(system).to_be_checked()
    assert page.evaluate("appearanceEvents") == [
        {"theme": "dark", "mode": "system", "contrast": "standard"}, "resize"]
    page.keyboard.press("ArrowLeft")
    expect(dark).to_be_checked()
    page.keyboard.press("Tab")
    page.keyboard.press("ArrowRight")
    expect(high).to_be_checked()
    expect(root).to_have_attribute("data-contrast", "high")
    page.emulate_media(color_scheme="light")
    page.keyboard.press("Escape")
    expect(panel).to_be_hidden()
    expect(button).to_be_focused()
    expect(root).to_have_attribute("data-theme", "dark")
    page.reload()
    expect(root).to_have_attribute("data-theme", "dark")
    expect(root).to_have_attribute("data-contrast", "high")
    button.click()
    expect(high).to_be_checked()
    light.check()
    expect(root).to_have_attribute("data-theme", "light")
    page.get_by_role("radio", name="Low").check()
    expect(root).to_have_attribute("data-contrast", "low")
    page.keyboard.press("Tab")
    expect(panel).to_be_hidden()
    button.click()
    page.mouse.click(2, 2)
    expect(panel).to_be_hidden()
    expect(button).to_have_attribute("aria-expanded", "false")


with sync_playwright() as pw:
    opts = {}
    if os.name == "nt" and not Path(pw.chromium.executable_path).exists():
        opts["channel"] = "msedge"
    browser = pw.chromium.launch(headless=True, **opts)
    for mobile in (False, True):
        page = browser.new_page(viewport={"width": 320 if mobile else 1380, "height": 720},
                                has_touch=mobile, is_mobile=mobile, color_scheme="light")
        check(page, mobile)
        if not mobile:
            check_palettes(page)
        check_sensing_views(page, mobile)
        page.close()
    browser.close()
    assert not errors, errors[:4]
    print("System theme, contrast, radar, heatmap, keyboard, touch and storage fallback passed.")
