"""Verify the four local display builds and package the smart home installer."""
import argparse
import json
from pathlib import Path
import struct
from zipfile import ZIP_DEFLATED, ZipFile

if __package__:
    from . import flash, release
    from .pack import root, render
else:
    import flash
    import release
    from pack import root, render


PROFILES = {"ttgo": "esp32", "ttgo-homekit": "esp32", "c3": "esp32c3", "c3-homekit": "esp32c3"}


def add_profile(bundle, name, build, page):
    chip = PROFILES[name]
    apple = name.endswith("-homekit")
    project = json.loads((build / "project_description.json").read_bytes())
    source = Path(project["project_path"])
    release.require(not (source / "src/secrets.h").exists(), "Use a clean build without secrets.h")
    for path in (root / "firmware/src").iterdir():
        if path.is_file() and path.suffix in (".c", ".h"):
            built = source / "src" / path.name
            release.require(built.read_bytes().replace(b"\r\n", b"\n") ==
                            path.read_bytes().replace(b"\r\n", b"\n"), f"Stale {name} source: {path.name}")
    files = release.check_build(chip, build, page)
    app = files["lolisoft_radar.bin"]
    display = b"ST7789 240x135 ready" if chip == "esp32" else b"72x40 display initialized"
    release.require(display in app, f"Missing display in {name}")
    release.require((b"Apple Home motion sensor ready" in app) == apple, f"Wrong profile for {name}")
    extra = struct.unpack_from("<HBBII16s", files["partition-table.bin"], 96)
    hap = (0x50AA, 1, 2, 0x310000, 0x10000, b"homekit".ljust(16, b"\0"))
    release.require(extra == hap if apple else extra[0] != 0x50AA, f"Wrong storage layout for {name}")
    files["sha256.txt"] = release.manifest(files)
    for filename, data in files.items():
        bundle[f"profiles/{name}/release/{chip}/{filename}"] = data
    for tool in ("tools/flash.py", "tools/targets.py"):
        bundle[f"profiles/{name}/{tool}"] = (root / tool).read_bytes()
    if apple:
        managed = source / "managed_components"
        for component in ("jsmn", "json_generator", "json_parser", "libsodium"):
            folder = managed / ("espressif__" + component)
            bundle[f"docs/licenses/{component}.txt"] = (folder / "LICENSE").read_bytes()
        bundle["docs/licenses/libsodium-upstream.txt"] = (
            managed / "espressif__libsodium/libsodium/LICENSE").read_bytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in PROFILES:
        parser.add_argument("--" + name, type=Path, required=True, dest=name, metavar="BUILD_DIR")
    parser.add_argument("--sdk", type=Path, required=True, help="Local esp-homekit-sdk checkout")
    args = vars(parser.parse_args())
    sdk = args.pop("sdk") / "components/homekit"
    files = {}
    page = render()
    for name, build in args.items():
        add_profile(files, name, build, page)
    for path in ("Smart Home.cmd", "tools/smart_home.py", "docs/SMART_HOME.md", "LICENSE",
                 "docs/THIRD_PARTY.md", "dashboard/FONT-LICENSE.txt"):
        files[path] = (root / path).read_bytes()
    for path in ("package.json", "package-lock.json", "device.js", "sensor.js", "radar.js",
                 "README.md", "radar.test.js"):
        files["tools/matter/" + path] = (root / "tools/matter" / path).read_bytes()
    for path in (root / "docs/licenses").glob("*.txt"):
        files["docs/licenses/" + path.name] = path.read_bytes()
    files["docs/licenses/mu_srp.txt"] = (sdk / "mu_srp/LICENSE").read_bytes()
    for name, path in (("esp-homekit-sdk", "esp_hap_core/src/esp_hap_main.c"),
                       ("hkdf-sha", "hkdf-sha/upstream/sha.h")):
        data = (sdk / path).read_bytes()
        files[f"docs/licenses/{name}.txt"] = data[:data.index(b"*/", data.index(b"Copyright")) + 2]

    folder = root / "dist/smart-home"
    for name, data in files.items():
        path = folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    for name, chip in PROFILES.items():
        flash.verify_package(folder / "profiles" / name / "release" / chip, chip)
    archive = folder.parent / "WiFi-Radar-Smart-Home.zip"
    with ZipFile(archive, "w", compression=ZIP_DEFLATED) as out:
        for name, data in sorted(files.items()):
            out.writestr("smart-home/" + name, data)
    with ZipFile(archive) as check:
        release.require(check.testzip() is None, "Damaged installer archive")
    print(f"Verified {len(PROFILES)} profiles and wrote {archive}")


if __name__ == "__main__":
    main()
