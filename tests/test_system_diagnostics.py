"""Synthetic /api/system checks. No device, network or WebSocket package needed."""

import io
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import ANY, Mock, call, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import check_device


class SystemTests(unittest.TestCase):
    def setUp(self):
        self.status = dict(board="ESP32-S3", session=123, version="3.2.0", uptime=5000)
        self.sample = {
            **self.status, "uptime": 6500, "revision": 2, "cores": 2, "mhz": 240,
            "idf": "v5.5", "reset": "Power on", "dieC": 34.5,
            "flashBytes": 16777216, "configuredBytes": 4194304,
            "appBytes": 1300000, "partitionBytes": 3000000,
            "heap": {"total": 300000, "free": 120000, "minimum": 90000, "largest": 80000},
            "psram": {"total": 8388608, "free": 8070000},
            "nvs": {"used": 22, "total": 630},
            "taskCount": 17, "windowMs": 1200, "cpu": [84.2, 45],
            "tasks": [{"name": "wifi", "cpu": 70.5}, {"name": "radar", "cpu": 42}],
        }

    def validate(self, **changes):
        data = {**self.sample, **changes}
        self.assertEqual(check_device.validate_system(json.dumps(data), self.status), data)

    def test_usage_is_per_core(self):
        # Combined task usage above 100% is possible on two cores.
        self.validate()
        self.validate(cpu=[None, 100])
        self.validate(cpu=[0, 0], tasks=[])

    def test_unsupported_features_and_single_core(self):
        for chip in ("ESP32", "ESP32-S2", "ESP32-C3", "ESP32-C6"):
            with self.subTest(chip=chip):
                self.status["board"] = self.sample["board"] = chip
                self.validate(cores=1, cpu=[None], windowMs=0, taskCount=0, tasks=[],
                              flashBytes=None, appBytes=None, dieC=None, psram=None, nvs=None)
                self.validate(cores=1, cpu=[25], tasks=[], psram=None)

    def test_reject_unknown_board(self):
        self.status["board"] = self.sample["board"] = "ESP32-H2"
        with self.assertRaises(ValueError):
            self.validate()

    def test_identity_and_chip_fields(self):
        for key, value in (("session", 124), ("board", "ESP32"), ("version", "3.2.1"),
                           ("uptime", 4999), ("cores", 0), ("revision", -1), ("mhz", True),
                           ("reset", ""), ("idf", None), ("dieC", True), ("dieC", float("inf"))):
            with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                self.validate(**{key: value})

    def test_memory_and_storage_bounds(self):
        cases = [
            {"flashBytes": 2097152}, {"configuredBytes": 0}, {"appBytes": 3000001},
            {"partitionBytes": 5000000}, {"heap": None},
            {"heap": {**self.sample["heap"], "minimum": 120001}},
            {"heap": {**self.sample["heap"], "largest": 120001}},
            {"heap": {**self.sample["heap"], "free": 300001}},
            {"psram": {"total": 10, "free": 11}}, {"nvs": {"total": 10, "used": -1}},
        ]
        for data in cases:
            with self.subTest(data=data), self.assertRaises(ValueError):
                self.validate(**data)

    def test_bad_runtime_measurements(self):
        cases = [
            {"windowMs": 0}, {"windowMs": -1}, {"windowMs": 7000}, {"taskCount": 1},
            {"cpu": [100]}, {"cpu": [True, 1]}, {"cpu": [101, 2]}, {"cpu": [0, -0.5]},
            {"tasks": [{"name": "wifi", "cpu": 1}] * 7},
            {"tasks": [{"name": "  ", "cpu": 1}]}, {"tasks": [{"name": "wifi", "cpu": 101}]},
        ]
        for data in cases:
            with self.subTest(data=data), self.assertRaises(ValueError):
                self.validate(**data)

    def test_older_versions_skip_system_endpoint(self):
        for version in (None, "2.0.0", "3.0.2", "3.1.9"):
            status = {"version": version} if version else {}
            opener = Mock()
            check_device.inspect_system(opener, "http://example.invalid", status)
            opener.open.assert_not_called()

    def inspect(self, first, last):
        opener = Mock()
        opener.open.side_effect = [io.BytesIO(json.dumps(data).encode()) for data in (first, last)]
        output = io.StringIO()
        with patch.object(check_device.time, "sleep", opener.delay), patch("sys.stdout", output):
            check_device.inspect_system(opener, "http://example.invalid", self.status)
        read = call.open("http://example.invalid/api/system", timeout=5)
        self.assertEqual(opener.mock_calls, [read, call.delay(ANY), read])
        self.assertGreaterEqual(opener.delay.call_args.args[0], 1.15)
        return output.getvalue()

    def test_warmup_and_second_read(self):
        first = {**self.sample, "windowMs": 0, "cpu": [None, None], "tasks": [], "uptime": 5300}
        output = self.inspect(first, self.sample)
        self.assertIn("84.2%", output)
        self.assertIn("wifi", output)

    def test_runtime_stats_disabled_on_later_firmware(self):
        self.status["version"] = "3.10.0"
        first = {**self.sample, **self.status, "cpu": [None, None], "windowMs": 0, "tasks": [],
                 "flashBytes": None, "dieC": None}
        output = self.inspect(first, {**first, "uptime": 6200})
        self.assertIn("unavailable, unavailable", output)

    def test_reject_stale_or_restarted_second_read(self):
        with self.assertRaisesRegex(ValueError, "stale"):
            self.inspect(self.sample, self.sample)
        with self.assertRaisesRegex(ValueError, "identity"):
            self.inspect(self.sample, {**self.sample, "session": 456, "uptime": 7700})


if __name__ == "__main__":
    unittest.main()
