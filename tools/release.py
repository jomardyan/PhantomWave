"""Validate ESP-IDF builds and assemble local GitHub release assets for five chips.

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

if __package__:
    from .pack import render, root
    from .targets import TARGETS, target_manifest, verify_images
else:
    from pack import render, root
    from targets import TARGETS, target_manifest, verify_images

VERSION = (root / "firmware/version.txt").read_text().strip()
NAME = f"lolisoft-wifi-radar-v{VERSION}"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def manifest(files):
    return "".join(f"{digest(blob)}  {name}\n" for name, blob in sorted(files.items())).encode()


def check_build(chip, directory, page):
    """Check IDF flash layout, application metadata, and the actual embedded UI."""
    metadata = target_manifest(chip, VERSION)
    args = json.loads((directory / "flasher_args.json").read_bytes())
    require(args["extra_esptool_args"]["chip"] == chip, f"Wrong target for {chip}")
    paths = {"bootloader.bin": "bootloader/bootloader.bin",
             "partition-table.bin": "partition_table/partition-table.bin",
             "lolisoft_radar.bin": "lolisoft_radar.bin"}
    offsets = {offset: paths[name] for offset, name in metadata["flash_files"].items()}
    require(args["flash_files"] == offsets, f"Unexpected {chip} image set or flash offsets")
    require(args["flash_settings"] == metadata["flash_settings"], f"Wrong flash settings for {chip}")
    files = {name: (directory / path).read_bytes() for name, path in paths.items()}
    require(verify_images(chip, files) == VERSION, f"Wrong application version for {chip}")
    app = files["lolisoft_radar.bin"]
    sdk = app[144:176].rstrip(b"\0").decode()
    require(sdk.startswith("v5.5") and "dirty" not in sdk, f"Unexpected ESP-IDF build: {sdk}")
    embedded = (root / "firmware/src/dashboard.html.gz").read_bytes()
    require(gzip.decompress(embedded) == page and embedded in app, f"Stale {chip} dashboard")
    # The bundle intentionally contains only the bootloader, partition table and app.
    # No flash dump or provisioned NVS partition is ever read.
    files["manifest.json"] = (json.dumps(metadata, indent=2) + "\n").encode()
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
                "tools/flash.py", "tools/targets.py", f"docs/releases/v{VERSION}.md"):
        require(key in result, f"Release file missing: {key}")
    return result


def package(directories, page):
    require(directories.keys() == TARGETS.keys(), "Provide builds for all five release targets")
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
    for chip in TARGETS:
        parser.add_argument("--" + chip, type=Path, help=f"{chip} build directory")
    parser.add_argument("--check-only", action="store_true", help="Validate selected builds without packaging")
    args = parser.parse_args()
    require(re.fullmatch(r"\d+\.\d+\.\d+", VERSION), "Invalid firmware/version.txt")
    require(not (root / "firmware/src/secrets.h").exists(), "Remove private settings from the release checkout")
    dirs = {chip: value for chip in TARGETS if (value := getattr(args, chip))}
    if not dirs or (not args.check_only and len(dirs) != len(TARGETS)):
        flags = ", ".join("--" + chip for chip in TARGETS)
        parser.error(f"Provide all build directories ({flags}), or use --check-only with one or more")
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
