"""Exercise the smart home chooser with fake firmware, ports and processes."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import call, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import smart_home as setup


class SmartHomeTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name) / "Smart Home"
        self.mock(setup, "ROOT", self.root)
        self.ports = self.mock(setup.list_ports, "comports", return_value=[
            SimpleNamespace(device="COM8", description="USB bridge"),
            SimpleNamespace(device="/dev/ttyUSB0", description="USB serial"),
        ])
        self.run_process = self.mock(setup.subprocess, "run")
        self.version = self.mock(setup.subprocess, "check_output", return_value="v22.13.0\n")
        self.which = self.mock(setup.shutil, "which", side_effect=lambda name: name)

    def mock(self, obj, key, *args, **kwargs):
        replacement = patch.object(obj, key, *args, **kwargs)
        self.addCleanup(replacement.stop)
        return replacement.start()

    def invoke(self, *answers, status=0):
        out = StringIO()
        with patch("builtins.input", side_effect=answers), redirect_stdout(out):
            result = setup.main()
        self.assertEqual(result, status, out.getvalue())
        return out.getvalue()

    def profile(self, name, chip, source=False):
        base = self.root / "dist" / "smart-home" if source else self.root
        folder = base / "profiles" / name
        for file in ("tools/flash.py", "tools/targets.py", f"release/{chip}/sha256.txt"):
            path = folder / file
            path.parent.mkdir(parents=True, exist_ok=True)
            path.touch()
        return str(folder / "tools" / "flash.py")

    def companion(self):
        folder = self.root / "tools" / "matter"
        folder.mkdir(parents=True)
        for file in ("package.json", "package-lock.json", "radar.js"):
            (folder / file).touch()
        return folder

    def test_flash_profiles_and_pairing_instructions(self):
        for board, model, chip, answer, port, button in [
                ("1", "ttgo", "esp32", "com8", "COM8", "GPIO35"),
                ("2", "c3", "esp32c3", "1", "/dev/ttyUSB0", "BOOT")]:
            for mode, suffix in (("1", "-homekit"), ("4", "")):
                with self.subTest(model=model, mode=mode):
                    flash = self.profile(model + suffix, chip)
                    output = self.invoke(mode, board, answer, "FLASH")
                    self.run_process.assert_called_once_with(
                        [sys.executable, "-B", flash, "--chip", chip, "--port", port,
                         "--baud", "460800"], check=True)
                    self.run_process.reset_mock()
                    self.assertIn("bootloader", output)
                    self.assertIn("firmware", output)
                    self.assertEqual(button in output, mode == "1")
                    self.assertEqual("Add Accessory" in output, mode == "1")

    def test_source_checkout_and_failed_verification(self):
        flash = self.profile("c3", "esp32c3", source=True)
        self.run_process.side_effect = subprocess.CalledProcessError(1, ["flash.py"])
        message = self.invoke("4", "2", "COM8", "FLASH", status=1)
        self.assertIn(flash, self.run_process.call_args.args[0])
        self.assertNotIn("Firmware installed", message)

    def test_no_flash_without_profile_port_and_confirmation(self):
        self.assertIn("docs/SMART_HOME.md", self.invoke("1", "1", status=1))
        self.profile("ttgo-homekit", "esp32")
        self.invoke("")
        self.invoke("1", "")
        self.invoke("1", "1", "")
        self.invoke("1", "1", "COM8", "")
        self.invoke("1", "1", "COM8", "yes")
        self.invoke("1", "1", "--port", status=1)
        self.ports.return_value = []
        self.invoke("1", "1", status=1)
        self.run_process.assert_not_called()

    def test_matter_modes_do_not_flash_or_require_serial(self):
        folder = self.companion()
        npm = "npm.cmd" if sys.platform == "win32" else "npm"
        for mode, note in (("2", "Developer"), ("3", "experimental")):
            output = self.invoke(mode, "192.168.3.4")
            self.assertIn(note, output)
            self.assertIn("hub", output)
            self.assertEqual(self.run_process.call_args_list, [
                call([npm, "ci", "--ignore-scripts", "--no-fund", "--no-audit"], cwd=folder, check=True),
                call([npm, "start", "--", "http://192.168.3.4/"], cwd=folder, check=True)])
            self.run_process.reset_mock()
        self.ports.assert_not_called()

    def test_matter_requires_node_and_local_device(self):
        self.companion()
        self.version.return_value = "v22.12.1"
        self.assertIn("22.13", self.invoke("2", status=1))
        self.version.return_value = "v24.0.1"
        self.invoke("2", "--help", status=1)
        self.which.side_effect = None
        self.which.return_value = None
        self.assertIn("npm", self.invoke("3", status=1))
        self.run_process.assert_not_called()

    def test_addresses(self):
        for ip in ("10.0.0.1", "172.16.0.6", "172.31.0.254", "192.168.0.27"):
            self.assertEqual(setup.radar_url("http://" + ip + "/"), f"http://{ip}/")
        for bad in ("--ignore-scripts", "localhost", "127.0.0.1", "172.32.0.1", "8.8.8.8",
                    "10.1.1.999", "http://10.1.2.3@remote", "10.0.0.1/ & echo example",
                    "10.0.0.1:8080", "10.0.0.1/?a=b", "https://192.168.0.2/"):
            with self.subTest(bad=bad), self.assertRaises(setup.SetupError):
                setup.radar_url(bad)
