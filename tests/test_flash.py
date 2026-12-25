"""Check the installer without opening a serial port or executing esptool."""
from hashlib import sha256
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import flash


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

    def populate(self, chip):
        base = self.root / "release" / chip
        base.mkdir(parents=True)
        lines = []
        for name in ("bootloader.bin", "partition-table.bin", "lolisoft_radar.bin"):
            data = (chip + name).encode()
            (base / name).write_bytes(data)
            lines.append(f"{sha256(data).hexdigest()}  {name}\n")
        (base / "sha256.txt").write_text("".join(lines))
        return base

    def test_both_layouts(self):
        for target, offset, speed in (("esp32s3", "0x0", "80m"), ("esp32", "0x1000", "40m")):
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


if __name__ == "__main__":
    unittest.main()
