"""Read-only /api/sensors checks using synthetic snapshots."""

import io
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import check_device


class SensorTests(unittest.TestCase):
    def setUp(self):
        self.status = dict(board="ESP32-S3", session=123, version="3.4.0", uptime=5000)
        self.module = dict(slot=1, name="Office", type="bme280", pin=8, pin2=9, address=118,
                           interval=5, enabled=True, invert=False, state="ok", at=5100,
                           values=[23.5, 48, 1013.2])
        self.sample = dict(board="ESP32-S3", session=123, uptime=5200, pins=[4, 8, 9], adc=[4],
                           modules=[self.module])

    def validate(self, **changes):
        sample = {**self.sample, **changes}
        self.assertEqual(check_device.validate_sensors(json.dumps(sample), self.status), sample)

    def test_empty_and_unavailable(self):
        self.validate(modules=[])
        for state in ("disabled", "waiting", "error"):
            self.validate(modules=[dict(self.module, state=state, enabled=state != "disabled",
                                        at=5100 if state == "error" else 0, values=[])])

    def test_invalid_snapshot(self):
        for changes in (dict(session=321), dict(board="ESP32"), dict(uptime=4999),
                        dict(pins=[8, 8, 9]), dict(adc=[]), dict(modules=None),
                        dict(modules=[self.module] * 2)):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                self.validate(**changes)

    def test_invalid_module(self):
        for changes in (dict(slot=7), dict(type="other"), dict(pin=11), dict(pin2=10),
                        dict(enabled=False), dict(state="error"), dict(at=0), dict(at=5201),
                        dict(values=[24]), dict(values=[False, 50, 1000]),
                        dict(values=[22, float("inf"), 1000])):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                self.validate(modules=[dict(self.module, **changes)])

    def test_gpio_levels(self):
        for kind, maximum in (("output", 1), ("analog", 4095)):
            module = dict(self.module, type=kind, pin=4, pin2=0, address=0)
            self.validate(modules=[dict(module, values=[float(maximum)])])
            for value in (0.5, -1, maximum + 1):
                with self.subTest(kind=kind, value=value), self.assertRaises(ValueError):
                    self.validate(modules=[dict(module, values=[value])])

    def test_ttgo_retained_slots(self):
        self.status.update(board="ESP32")
        self.sample.update(board="ESP32", pins=[21, 22, 25, 26, 27, 32, 33], adc=[32, 33, 36, 39])
        bus = dict(self.module, enabled=False, state="disabled", at=0, values=[], pin=18, pin2=19)
        output = dict(bus, slot=2, type="output", pin=4, pin2=0, address=0)
        soil = dict(output, slot=3, type="soil", pin=34)
        self.validate(modules=[bus, output, soil, dict(self.module, slot=4, pin=21, pin2=22)])
        self.validate(modules=[dict(bus, pin=21, pin2=23), dict(soil, pin=35)])
        for module in (dict(bus, pin=21, enabled=True, state="waiting"),
                       dict(output, enabled=True, state="waiting"),
                       dict(soil, enabled=True, state="waiting"),
                       dict(bus, pin2=34), dict(output, pin=5), dict(soil, pin=18)):
            with self.subTest(module=module), self.assertRaises(ValueError):
                self.validate(modules=[module])
        with self.assertRaises(ValueError):
            self.validate(pins=[21, 22], modules=[output])
        self.status.update(board="ESP32-S3")
        with self.assertRaises(ValueError):
            self.validate(board="ESP32-S3", modules=[output])

    def test_read_only_version_gate(self):
        opener = Mock()
        origin = "http://example.invalid"
        for status in ({}, {"version": "2.0.0"}, {"version": "3.3.9"}):
            check_device.inspect_sensors(opener, origin, status)
        opener.open.assert_not_called()
        for version in ("3.4.0", "3.10.0"):
            opener.reset_mock()
            opener.open.return_value = io.BytesIO(json.dumps(self.sample).encode())
            with patch("sys.stdout", new_callable=io.StringIO) as output:
                check_device.inspect_sensors(opener, origin, dict(self.status, version=version))
            opener.open.assert_called_once_with(origin + "/api/sensors", timeout=5)
            self.assertIn("bme280", output.getvalue())


if __name__ == "__main__":
    unittest.main()
