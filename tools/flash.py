"""Flash a verified release via esptool 5. Use --port and --chip explicitly."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys

if __package__:
    from .targets import TARGETS, target_manifest, verify_images
else:
    from targets import TARGETS, target_manifest, verify_images


def verify_package(base, chip):
    entries = {}
    for line in (base / "sha256.txt").read_text(encoding="ascii").splitlines():
        checksum, name = line.split()
        if name in entries:
            raise ValueError(f"Duplicate checksum for {name}")
        entries[name] = checksum
    expected = {"bootloader.bin", "partition-table.bin", "lolisoft_radar.bin"}
    metadata = base / "manifest.json"
    if metadata.is_file():
        expected.add(metadata.name)
    if entries.keys() != expected:
        raise ValueError("Missing or unexpected checksum entries")
    files = {name: (base / name).read_bytes() for name in expected}
    for name, data in files.items():
        if hashlib.sha256(data).hexdigest() != entries[name]:
            raise ValueError(f"Checksum mismatch in {name}")
    version = verify_images(chip, files)
    layout = target_manifest(chip, version)
    if metadata.name in files:
        if json.loads(files[metadata.name]) != layout:
            raise ValueError(f"Manifest does not match {chip} images and flash settings")
    elif chip not in ("esp32", "esp32s3") or tuple(map(int, version.split("."))) >= (3, 3, 0):
        # Older ESP32 and ESP32-S3 release ZIPs provided only sha256.txt.
        raise ValueError(f"Missing manifest.json for {chip} v{version}")
    return layout


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--chip", required=True, choices=TARGETS)
    parser.add_argument("--port", required=True)
    parser.add_argument("--baud", type=int, default=460800)
    args = parser.parse_args()
    base = Path(__file__).resolve().parents[1] / "release" / args.chip
    if not (base / "sha256.txt").is_file():
        raise SystemExit("No firmware package found. Extract the named release ZIP from GitHub Releases "
                         "or follow the source build instructions in README.md.")
    try:
        layout = verify_package(base, args.chip)
    except (OSError, KeyError, ValueError) as exc:
        raise SystemExit(f"Cannot verify firmware. Flash canceled. {exc}") from exc
    settings = layout["flash_settings"]
    images = [arg for pair in layout["flash_files"].items() for arg in pair]
    # Keep explicit --chip and esptool's default chip and revision checks enabled.
    subprocess.run([
        sys.executable, "-m", "esptool", "--chip", args.chip, "--port", args.port,
        "-b", str(args.baud), "write-flash", "--flash-mode", settings["flash_mode"],
        "--flash-freq", settings["flash_freq"], "--flash-size", settings["flash_size"], *images,
    ], cwd=base, check=True)


if __name__ == "__main__":
    main()
