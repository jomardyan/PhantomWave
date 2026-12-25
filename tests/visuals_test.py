"""Exercise WebGL and the fallback with synthetic input, offline.

uv run --with playwright tests/visuals_test.py [--screenshots DIRECTORY]
"""
import argparse
import os
from pathlib import Path
import struct
from playwright.sync_api import sync_playwright, expect


ROOT = Path(__file__).resolve().parents[1] / 'dashboard'
SETUP = """
window.testRows = Array.from({length: 240}, (_,j) => {
 let t = j / 4, phase = (t + 42) % 48;
 let a = Math.round(7 + Math.sin(t*7)*4 + 56*Math.exp(-(((phase-5)/4.2)**2))
     + 70*Math.exp(-(((phase-22)/2)**2))+55*Math.exp(-(((phase-35)/3.7)**2)));
 return {t: 100000+j*250, a, r:-54, p:20, b:Array.from({length:24},(_,i)=>
     Math.round(Math.min(100,a*(.34+.87*(.5+.5*Math.sin(i*1.1+t*.67))**2))))};
});
window.testState = {session:11, demo:true, state:'motion', led:{
 supported:true,ok:true,mode:'heatmap',heat:69,red:240,green:180,blue:20}};
window.flip = (which, rows=testRows,state=testState) => {
 document.querySelector('#sculpture').hidden = which!=='sculpture';
 document.querySelector('#painting').hidden = which!=='painting';
 window.RadarVisuals.render(which,rows,state);
};
window.RadarVisuals.mount(document.querySelector('#sculpture'), document.querySelector('#painting'));
"""


def exercise(browser, screenshots, fallback=False):
    page = browser.new_page(viewport={'width': 1280, 'height': 850}, accept_downloads=True)
    page.set_default_timeout(12000)
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.on('request', lambda req: errors.append('Unexpected request ' + req.url))
    page.set_content("""<!doctype html><meta charset="utf-8"><main class="wrap">
                      <div id="sculpture"></div><div id="painting" hidden></div></main>""")
    page.add_style_tag(content=(ROOT/'style.css').read_text(encoding='utf-8').replace('url(dm-sans.woff2)','none'))
    page.add_style_tag(path=ROOT/'sculpture.css')
    if fallback:
        page.evaluate("""() => {
          const native=HTMLCanvasElement.prototype.getContext;
          HTMLCanvasElement.prototype.getContext=function(name,...args) {
            return name==='webgl' ? null : native.call(this,name,...args);
          };
        }""")
    page.add_script_tag(path=ROOT/'sculpture.js')
    page.evaluate(SETUP)
    ui = lambda key: page.locator('[data-viz="'+key+'"]')

    def check(name):
        page.wait_for_timeout(145)
        assert not errors, (name, errors)
        assert page.evaluate('document.body.scrollWidth <= innerWidth'),name
        if screenshots:
            screenshots.mkdir(exist_ok=True,parents=True)
            page.locator('main').screenshot(path=screenshots/(name+'.png'))

    page.evaluate("flip('sculpture',[])")
    expect(page.locator('#sculpture .rv-empty')).to_be_visible()
    page.evaluate("flip('sculpture')")
    print('Renderer',ui('engine').inner_text())
    if fallback:
        expect(ui('engine')).to_have_text('Canvas')
        page.set_viewport_size({'width':320,'height':750})
    output = 'canvas-' if fallback else 'scene-'
    canvas = ui('stage').locator('canvas')
    for n in range(5):
        page.locator(f'[data-scene="{n}"]').click()
        expect(canvas).to_be_visible()
        check(output+str(n))
    page.evaluate("""() => {
        window.toast = () => {};
        window.trigger = (seq, slot, session=11) => flip('sculpture',testRows,
          {...testState,session,signatures:{sequence:seq,match:slot,names:['Left','Up','Right']}});
        trigger(0,0);
    }""")
    ui('gestures').check()
    page.evaluate("trigger(1,1); trigger(1,1)")
    expect(page.locator('[data-scene="0"]')).to_have_attribute('aria-pressed','true')
    page.evaluate("trigger(2,1,18)")
    expect(page.locator('[data-scene="0"]')).to_have_attribute('aria-pressed','true')
    page.evaluate("trigger(3,3,18)")
    expect(ui('pause')).to_have_text('Resume')
    page.evaluate("trigger(4,3,18)")
    ui('gestures').uncheck()
    page.evaluate("flip('sculpture')")
    ui('pause').click()
    expect(ui('pause')).to_have_text('Resume')
    page.evaluate("flip('sculpture',[])")
    expect(canvas).to_be_visible()
    ui('pause').click()
    expect(canvas).to_be_hidden()
    page.evaluate("flip('sculpture',testRows,{...testState,replay:true})")
    expect(ui('pause')).to_be_hidden()
    expect(ui('gestures')).to_be_hidden()
    canvas.press('+')
    expect(ui('percent')).to_have_text('105%')
    ui('home').click()
    expect(ui('percent')).to_have_text('100%')
    page.evaluate("flip('painting',[])")
    expect(ui('save')).to_be_disabled()
    page.evaluate("flip('painting')")
    expect(ui('save')).to_be_enabled()
    for n in range(3):
        page.locator(f'[data-art="{n}"]').click()
        page.locator(f'[data-palette="{n}"]').click()
        check(output+'painting-'+str(n))
    ui('record').click()
    expect(ui('save')).to_be_disabled()
    page.evaluate("""() => flip('painting',testRows.slice(-8).map(s=>({...s,t:s.t+5000})))""")
    ui('record').click()
    expect(ui('count')).to_have_text('8 snapshots')
    ui('recent').click()
    page.evaluate("flip('painting',testRows,{...testState,replay:true})")
    expect(ui('record')).to_be_hidden()
    expect(ui('origin')).to_contain_text('replay')
    if not fallback:
        with page.expect_download() as downloading:
            ui('save').click()
        png = downloading.value.path().read_bytes()
        assert png[:8] == b'\x89PNG\r\n\x1a\n'
        assert struct.unpack('>II',png[16:24])==(3840,2560)
        assert len(png)>10000
    page.evaluate("flip('sculpture',testRows,{...testState,state:'offline'})")
    expect(canvas).to_be_hidden()
    page.evaluate("RadarVisuals.leave()")
    assert not errors,errors
    page.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--screenshots',type=Path)
    args = parser.parse_args()
    with sync_playwright() as pw:
        opts = {}
        if os.name=='nt' and not Path(pw.chromium.executable_path).exists():
            opts['channel']='msedge'
        browser = pw.chromium.launch(headless=True,args=['--enable-unsafe-swiftshader'],**opts)
        exercise(browser,args.screenshots)
        exercise(browser,args.screenshots,True)
        browser.close()
        print('Visuals passed. All samples were simulated.')
