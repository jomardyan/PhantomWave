"""Shared ESP-IDF release layouts. Never take flash arguments from a downloaded file."""

import hashlib
import re
import struct


# ESP-IDF image chip ID, bootloader offset, configured flash frequency.
TARGETS = {
    "esp32":   (0,  "0x1000", "40m"),
    "esp32s2": (2,  "0x1000", "80m"),
    "esp32s3": (9,  "0x0",    "80m"),
    "esp32c3": (5,  "0x0",    "80m"),
    "esp32c6": (13, "0x0",    "80m"),
}


def target_manifest(chip, version):
    chip_id, boot, speed = TARGETS[chip]
    return {
        "format": 1, "chip": chip, "chip_id": chip_id, "version": version,
        "flash_settings": {"flash_mode": "dio", "flash_size": "4MB", "flash_freq": speed},
        "flash_files": {boot: "bootloader.bin", "0x8000": "partition-table.bin",
                        "0x10000": "lolisoft_radar.bin"},
    }


def verify_images(chip, files):
    """Check IDF image metadata independently of checksums and return the app version."""
    chip_id, boot, speed = TARGETS[chip]
    # esptool encodes 80 MHz as 0 on C6 to accommodate its ROM divider.
    size_freq = 0x20 if speed == "40m" or chip == "esp32c6" else 0x2F
    for name in ("bootloader.bin", "lolisoft_radar.bin"):
        image = files[name]
        if (len(image) < 208 or image[0] != 0xE9 or
                int.from_bytes(image[12:14], "little") != chip_id):
            raise ValueError(f"{name} is not a valid image for {chip}")
        if image[2:4] != bytes([2, size_freq]):
            raise ValueError(f"Unexpected {chip} flash settings in {name}")
        if image[23] != 1 or hashlib.sha256(image[:-32]).digest() != image[-32:]:
            raise ValueError(f"Bad image hash for {chip}/{name}")
    if len(files["bootloader.bin"]) > 0x8000 - int(boot, 16):
        raise ValueError(f"{chip} bootloader overlaps the partition table")
    # Check type, subtype, offset and size against firmware/partitions.csv.
    table = files["partition-table.bin"]
    partitions = [(0x50AA, 1, 2, 0x9000, 0x6000), (0x50AA, 1, 1, 0xF000, 0x1000),
                  (0x50AA, 0, 0, 0x10000, 0x300000)]
    if (not 96 <= len(table) <= 0x1000 or
            any(struct.unpack_from("<HBBII", table, i * 32) != entry for i, entry in enumerate(partitions))):
        raise ValueError(f"Unexpected {chip} partition table")
    app = files["lolisoft_radar.bin"]
    if len(app) > 0x300000:
        raise ValueError(f"{chip} application exceeds its partition")
    if app[32:36] != b"\x32\x54\xcd\xab" or app[80:112].rstrip(b"\0") != b"lolisoft_radar":
        raise ValueError(f"Wrong project for {chip}")
    version = app[48:80].rstrip(b"\0").decode("ascii")
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError(f"Invalid application version for {chip}")
    return version
