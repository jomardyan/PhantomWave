"""Build a self-contained offline preview and the identical gzip asset for ESP-IDF."""
from pathlib import Path
import base64
import gzip

root = Path(__file__).resolve().parents[1]
web = root / "dashboard"

def render():
    font = base64.b64encode((web / "dm-sans.woff2").read_bytes()).decode()
    license = (web / "FONT-LICENSE.txt").read_text(encoding="utf-8")
    page = (web / "index.html").read_text(encoding="utf-8")
    version = (root / "firmware/version.txt").read_text().strip()
    page = page.replace('<meta name="radar-version" content="demo">',
                        f'<meta name="radar-version" content="{version}">')
    css = (web / "style.css").read_text(encoding="utf-8")
    page = page.replace('<link rel="stylesheet" href="style.css">',
                        '<style>/* ' + license + ' */\n' + css.replace("dm-sans.woff2", "data:font/woff2;base64," + font) + '</style>')
    for asset in ("lab.css", "sculpture.css", "spatial.css", "signatures.css", "help.css", "system.css", "sensors.css", "appearance.css", "home.css"):
        css = (web / asset).read_text(encoding="utf-8")
        page = page.replace(f'<link rel="stylesheet" href="{asset}">', '<style>\n' + css + '\n</style>')
    for asset in ("sculpture.js", "spatial.js", "signatures.js", "lab.js", "insights.js",
                  "guide.js", "tips.js", "help.js", "system.js", "sensor-setup.js", "sensors.js", "appearance.js", "home.js", "app.js"):
        js = (web / asset).read_text(encoding="utf-8")
        page = page.replace(f'<script src="{asset}"></script>', '<script>\n' + js + '\n</script>')
    return page.encode("utf-8")

if __name__ == "__main__":
    page = render()
    (root / "WiFi Radar.html").write_bytes(page)
    packed = gzip.compress(page, compresslevel=9, mtime=0)
    (root / "firmware/src/dashboard.html.gz").write_bytes(packed)
    print(f"Dashboard {len(page):,} bytes | embedded {len(packed):,} bytes")
