"""Validate two fresh ESP-IDF builds and assemble local GitHub release assets.

Run from a clean Git checkout without secrets.h. This script never flashes or
publishes. See docs/RELEASING.md for build and verification instructions.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import re
import subprocess
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from pack import render, root

VERSION = (root / "firmware/version.txt").read_text().strip()
NAME = f"lolisoft-wifi-radar-v{VERSION}"
TARGETS = {"esp32s3": (9, "0x0", "80m"), "esp32": (0, "0x1000", "40m")}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def manifest(files):
    return "".join(f"{digest(blob)}  {name}\n" for name, blob in sorted(files.items())).encode()


def check_build(chip, directory, page):
    """Check IDF flash layout, application metadata, and the actual embedded UI."""
    chip_id, boot_offset, speed = TARGETS[chip]
    args = json.loads((directory / "flasher_args.json").read_bytes())
    require(args["extra_esptool_args"]["chip"] == chip, f"Wrong target for {chip}")
    offsets = {boot_offset: "bootloader/bootloader.bin", "0x8000": "partition_table/partition-table.bin",
               "0x10000": "lolisoft_radar.bin"}
    require(args["flash_files"] == offsets, f"Unexpected {chip} image set or flash offsets")
    require(args["flash_settings"] == {"flash_mode": "dio", "flash_size": "4MB", "flash_freq": speed},
            f"Wrong flash settings for {chip}")
    files = {Path(name).name: (directory / name).read_bytes() for name in offsets.values()}
    for name in ("bootloader.bin", "lolisoft_radar.bin"):
        image = files[name]
        require(len(image) > 176 and image[0] == 0xE9 and int.from_bytes(image[12:14], "little") == chip_id,
                f"{chip}/{name} is not a valid image for this target")
        if image[23] == 1:
            require(hashlib.sha256(image[:-32]).digest() == image[-32:], f"Bad image hash for {chip}/{name}")
    require(files["partition-table.bin"][:2] == b"\xaa\x50", f"Missing {chip} partition table")
    app = files["lolisoft_radar.bin"]
    require(app[48:80].rstrip(b"\0") == VERSION.encode() and app[80:112].rstrip(b"\0") == b"lolisoft_radar",
            f"Wrong project or version for {chip}")
    sdk = app[144:176].rstrip(b"\0").decode()
    require(sdk.startswith("v5.5") and "dirty" not in sdk, f"Unexpected ESP-IDF build: {sdk}")
    embedded = (root / "firmware/src/dashboard.html.gz").read_bytes()
    require(gzip.decompress(embedded) == page and embedded in app, f"Stale {chip} dashboard")
    # The bundle intentionally contains only the bootloader, partition table and app.
    # No flash dump or provisioned NVS partition is ever read.
    print(f"{chip} v{VERSION}, ESP-IDF {sdk}, {len(app):,} app bytes verified")
    return files


def git(*args):
    return subprocess.check_output(["git", *args], cwd=root)


def sources():
    require(not git("status", "--porcelain"), "Commit the reviewed source changes before packaging")
    names = git("ls-files", "-z").decode().split("\0")
    result = {}
    for name in filter(None, names):
        path = root / name
        require(not path.is_symlink() and path.is_file(), f"Unexpected linked file: {name}")
        require(not set(path.parts) & {".git", ".pio", "private-backups", "release", "dist", "build",
                                       "managed_components", "__pycache__", "secrets.h"}
                and not path.name.startswith(".env") and path.suffix not in {".pem", ".key", ".bin", ".zip"},
                f"Check tracked file before distribution: {name}")
        result[name] = path.read_bytes()
    for key in ("LICENSE", "docs/THIRD_PARTY.md", "dashboard/FONT-LICENSE.txt",
                "tools/flash.py", f"docs/releases/v{VERSION}.md"):
        require(key in result, f"Release file missing: {key}")
    return result


def package(directories, page):
    content = sources()
    content["WiFi Radar.html"] = page
    content["firmware/src/dashboard.html.gz"] = (root / "firmware/src/dashboard.html.gz").read_bytes()
    checked = {}
    for chip, directory in directories.items():
        project = Path(json.loads((directory / "project_description.json").read_bytes())["project_path"])
        require(not (project / "src/secrets.h").exists(), "Release build has private defaults")
        for name, data in content.items():
            if name.startswith("firmware/") and not name.endswith(".gitignore"):
                built = (project / Path(name).relative_to("firmware")).read_bytes()
                if not name.endswith(".gz"):
                    built, data = (b.replace(b"\r\n", b"\n") for b in (built, data))
                require(built == data, f"Rebuild {chip} from the release source: {name}")
        files = check_build(chip, directory, page)
        files["sha256.txt"] = manifest(files)
        checked[chip] = files
        for name, data in files.items():
            content[f"release/{chip}/{name}"] = data
    for chip, files in checked.items():
        folder = root / "release" / chip
        folder.mkdir(parents=True, exist_ok=True)
        for name, data in files.items():
            (folder / name).write_bytes(data)
    out = root / "dist" / f"v{VERSION}"
    out.mkdir(parents=True, exist_ok=True)
    bundle = out / (NAME + ".zip")
    with ZipFile(bundle, "w") as archive:
        for name, data in sorted(content.items()):
            info = ZipInfo(f"{NAME}/{name}")
            info.external_attr = 0o100644 << 16
            archive.writestr(info, data, compress_type=ZIP_DEFLATED, compresslevel=9)
    with ZipFile(bundle) as archive:
        require(archive.testzip() is None and len(archive.namelist()) == len(content), "ZIP check failed")
    preview = out / (NAME + "-demo.html")
    preview.write_bytes(page)
    (out / "SHA256SUMS.txt").write_bytes(manifest({bundle.name: bundle.read_bytes(), preview.name: page}))
    print(f"Verified {len(content)} archive entries. Release assets in {out}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--esp32s3", type=Path, help="ESP32-S3 build directory")
    parser.add_argument("--esp32", type=Path, help="Classic ESP32 build directory")
    parser.add_argument("--check-only", action="store_true", help="Validate one or both builds without packaging")
    args = parser.parse_args()
    require(re.fullmatch(r"\d+\.\d+\.\d+", VERSION), "Invalid firmware/version.txt")
    require(not (root / "firmware/src/secrets.h").exists(), "Remove private settings from the release checkout")
    dirs = {chip: value for chip in TARGETS if (value := getattr(args, chip))}
    if not dirs or (not args.check_only and len(dirs) != len(TARGETS)):
        parser.error("Provide --esp32s3 and --esp32, or use --check-only with a single target")
    page = render()
    if args.check_only:
        for chip, directory in dirs.items():
            check_build(chip, directory, page)
    else:
        package(dirs, page)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as exc:
        raise SystemExit(f"Release validation failed: {exc}") from exc
