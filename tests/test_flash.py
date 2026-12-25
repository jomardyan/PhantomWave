"""Test release validation and flashing with synthetic files and no serial port."""
import gzip
from hashlib import sha256
import io
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import flash
import release


# Independent expected values from IDF 5.5 and esptool's image header encodings.
LAYOUTS = {
    "esp32": (0, "0x1000", "40m", 0x20),
    "esp32s2": (2, "0x1000", "80m", 0x2F),
    "esp32s3": (9, "0x0", "80m", 0x2F),
    "esp32c3": (5, "0x0", "80m", 0x2F),
    "esp32c6": (13, "0x0", "80m", 0x20),
}
PAGE = b"<html>Mock dashboard</html>"
EMBEDDED = gzip.compress(PAGE, mtime=0)


def fixtures(chip, version):
    chip_id, _, _, size_freq = LAYOUTS[chip]

    def image(app):
        blob = bytearray(256)
        blob[:4] = bytes([0xE9, 1, 2, size_freq])
        struct.pack_into("<H", blob, 12, chip_id)
        blob[23] = 1
        if app:
            struct.pack_into("<I", blob, 32, 0xABCD5432)
            struct.pack_into("32s32s", blob, 48, version.encode(), b"lolisoft_radar")
            struct.pack_into("32s", blob, 144, b"v5.5.4")
            blob.extend(EMBEDDED)
        return bytes(blob) + sha256(blob).digest()

    table = bytearray(3072)
    struct.pack_into("<HBBII", table, 0, 0x50AA, 1, 2, 0x9000, 0x6000)
    struct.pack_into("<HBBII", table, 32, 0x50AA, 1, 1, 0xF000, 0x1000)
    struct.pack_into("<HBBII", table, 64, 0x50AA, 0, 0, 0x10000, 0x300000)
    return {"bootloader.bin": image(False), "partition-table.bin": bytes(table),
            "lolisoft_radar.bin": image(True)}


class FlashTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.runner = patch.object(flash.subprocess, "run")
        self.run_tool = self.runner.start()
        self.addCleanup(self.runner.stop)

    def invoke(self, chip):
        argv = ["flash.py", "--chip", chip, "--port", "mock-device"]
        with patch.object(flash, "__file__", str(self.root / "tools" / "flash.py")), patch.object(sys, "argv", argv):
            flash.main()

    def populate(self, chip, version="3.3.0", metadata=True):
        base = self.root / "release" / chip
        base.mkdir(parents=True, exist_ok=True)
        files = fixtures(chip, version)
        if metadata:
            files["manifest.json"] = json.dumps(flash.target_manifest(chip, version)).encode()
        for name, data in files.items():
            (base / name).write_bytes(data)
        self.rehash(base)
        return base

    def rehash(self, base):
        files = {p.name: p.read_bytes() for p in base.iterdir() if p.name != "sha256.txt"}
        (base / "sha256.txt").write_bytes(release.manifest(files))

    def test_five_layouts(self):
        self.assertEqual(LAYOUTS.keys(), flash.TARGETS.keys())
        for target, (_, offset, speed, _) in LAYOUTS.items():
            with self.subTest(target=target):
                base = self.populate(target)
                self.invoke(target)
                args = self.run_tool.call_args
                self.assertEqual(args.kwargs, {"cwd": base, "check": True})
                self.assertEqual(args.args[0], [
                    sys.executable, "-m", "esptool", "--chip", target, "--port", "mock-device",
                    "-b", "460800", "write-flash", "--flash-mode", "dio", "--flash-freq", speed,
                    "--flash-size", "4MB", offset, "bootloader.bin", "0x8000", "partition-table.bin",
                    "0x10000", "lolisoft_radar.bin",
                ])
        self.assertEqual(self.run_tool.call_count, 5)

    def test_legacy_releases(self):
        for chip in ("esp32", "esp32s3"):
            self.populate(chip, version="3.2.0", metadata=False)
            self.invoke(chip)
        self.assertEqual(self.run_tool.call_count, 2)

    def test_manifest_required_for_new_releases(self):
        for chip in LAYOUTS:
            self.populate(chip, metadata=False)
            with self.assertRaisesRegex(SystemExit, "Missing manifest"):
                self.invoke(chip)
        self.run_tool.assert_not_called()

    def test_wrong_chip_even_with_matching_hashes(self):
        for image in ("bootloader.bin", "lolisoft_radar.bin"):
            base = self.populate("esp32c3")
            (base / image).write_bytes(fixtures("esp32s3", "3.3.0")[image])
            self.rehash(base)
            with self.subTest(image=image), self.assertRaisesRegex(SystemExit, "valid image for esp32c3"):
                self.invoke("esp32c3")
        self.run_tool.assert_not_called()

    def test_bad_image_hash_and_partition(self):
        for image, offset in (("partition-table.bin", 4), ("partition-table.bin", 36),
                              ("partition-table.bin", 70), ("lolisoft_radar.bin", 70)):
            base = self.populate("esp32c6")
            blob = bytearray((base / image).read_bytes())
            blob[offset] ^= 1
            (base / image).write_bytes(blob)
            self.rehash(base)
            with self.subTest(image=image, offset=offset), self.assertRaisesRegex(SystemExit, "image hash|partition table"):
                self.invoke("esp32c6")
        self.run_tool.assert_not_called()

    def test_bad_header_with_recomputed_hashes(self):
        for offset, error in ((3, "flash settings"), (80, "Wrong project")):
            base = self.populate("esp32s3")
            path = base / "lolisoft_radar.bin"
            body = bytearray(path.read_bytes()[:-32])
            body[offset] ^= 1
            path.write_bytes(body + sha256(body).digest())
            self.rehash(base)
            with self.subTest(offset=offset), self.assertRaisesRegex(SystemExit, error):
                self.invoke("esp32s3")
        self.run_tool.assert_not_called()

    def test_wrong_manifest_metadata(self):
        for key, value in (("chip", "esp32"), ("chip_id", 9), ("version", "3.2.0"),
                           ("flash_files", {"0x0": "wrong.bin"}), ("flash_settings", {})):
            base = self.populate("esp32s2")
            metadata = base / "manifest.json"
            data = json.loads(metadata.read_bytes())
            data[key] = value
            metadata.write_text(json.dumps(data))
            self.rehash(base)
            with self.subTest(field=key), self.assertRaisesRegex(SystemExit, "Manifest does not match"):
                self.invoke("esp32s2")
        self.run_tool.assert_not_called()

    def test_no_images(self):
        with self.assertRaisesRegex(SystemExit, "release ZIP"):
            self.invoke("esp32s3")
        self.run_tool.assert_not_called()

    def test_bad_image(self):
        base = self.populate("esp32")
        (base / "lolisoft_radar.bin").write_bytes(b"bad")
        with self.assertRaisesRegex(SystemExit, "Checksum mismatch"):
            self.invoke("esp32")
        self.run_tool.assert_not_called()

    def test_incomplete_manifest(self):
        base = self.populate("esp32s3")
        (base / "sha256.txt").write_text("")
        with self.assertRaisesRegex(SystemExit, "Cannot verify"):
            self.invoke("esp32s3")
        self.run_tool.assert_not_called()

    def test_duplicate_checksum(self):
        checksums = self.populate("esp32s2") / "sha256.txt"
        checksums.write_bytes(checksums.read_bytes() * 2)
        with self.assertRaisesRegex(SystemExit, "Duplicate checksum"):
            self.invoke("esp32s2")
        self.run_tool.assert_not_called()

    def test_release_metadata_round_trip(self):
        dashboard = self.root / "firmware/src/dashboard.html.gz"
        dashboard.parent.mkdir(parents=True)
        dashboard.write_bytes(EMBEDDED)
        for chip, (chip_id, offset, speed, _) in LAYOUTS.items():
            directory = self.root / "build" / chip
            files = {offset: "bootloader/bootloader.bin", "0x8000": "partition_table/partition-table.bin",
                     "0x10000": "lolisoft_radar.bin"}
            images = fixtures(chip, release.VERSION)
            for name in files.values():
                path = directory / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(images[path.name])
            args = dict(extra_esptool_args=dict(chip=chip), flash_files=files,
                        flash_settings=dict(flash_mode="dio", flash_size="4MB", flash_freq=speed))
            flasher = directory / "flasher_args.json"
            flasher.write_text(json.dumps(args))
            with self.subTest(chip=chip), patch.object(release, "root", self.root), \
                    patch.object(sys, "stdout", io.StringIO()):
                result = release.check_build(chip, directory, PAGE)
                base = self.root / "release" / chip
                base.mkdir(parents=True)
                for name, blob in result.items():
                    (base / name).write_bytes(blob)
                (base / "sha256.txt").write_bytes(release.manifest(result))
                layout = flash.verify_package(base, chip)
                self.assertEqual(layout["chip_id"], chip_id)
                self.assertEqual(layout["version"], release.VERSION)
                args["flash_settings"]["flash_freq"] = "20m"
                flasher.write_text(json.dumps(args))
                with self.assertRaisesRegex(ValueError, "flash settings"):
                    release.check_build(chip, directory, PAGE)
                args["flash_settings"]["flash_freq"] = speed
                files["0x9000"] = "nvs.bin"
                flasher.write_text(json.dumps(args))
                with self.assertRaisesRegex(ValueError, "image set"):
                    release.check_build(chip, directory, PAGE)
        self.run_tool.assert_not_called()

    def test_packaging_requires_all_five_and_check_only_accepts_subsets(self):
        flags = [value for chip in LAYOUTS for value in ("--" + chip, chip + "-build")]
        with patch.object(release, "root", self.root), patch.object(release, "render", return_value=PAGE), \
                patch.object(release, "check_build") as check, patch.object(release, "package") as package:
            with patch.object(sys, "argv", ["release.py", *flags[:-2]]), patch.object(sys, "stderr", io.StringIO()):
                with self.assertRaises(SystemExit):
                    release.main()
            package.assert_not_called()
            with patch.object(sys, "argv", ["release.py", "--check-only", *flags[-2:]]):
                release.main()
            check.assert_called_once_with("esp32c6", Path("esp32c6-build"), PAGE)
            with patch.object(sys, "argv", ["release.py", *flags]):
                release.main()
            package.assert_called_once_with({chip: Path(chip + "-build") for chip in LAYOUTS}, PAGE)


if __name__ == "__main__":
    unittest.main()
