"""Run with python -m unittest discover -s tests -p test_setup_wifi.py"""

from pathlib import Path
import queue
import sys
import threading
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools import setup_wifi as setup


class MockBoard:
    def __init__(self, replies):
        self.replies = iter(replies)
        self.writes = []
        self.now = 0
        self.resets = 0
        self.cancelled = False

    def reset_input_buffer(self):
        self.resets += 1

    def write(self, data):
        self.writes.append(data)
        return len(data)

    def read_until(self, delimiter, size):
        self.now += 0.2
        return next(self.replies, b"")

    def wait(self, seconds):
        self.now += seconds

    def is_set(self):
        return self.cancelled

    def exchange(self, packet=None):
        self.progress = []
        return setup.exchange(self, packet, self, self.progress.append, lambda: self.now)


class SetupTests(unittest.TestCase):
    packet = setup.network_command("Łódź 2.4", "test pass")
    ready = b"RADAR_READY http://192.168.10.45/\r\n"
    url = "http://192.168.10.45/"

    def test_exact_firmware_encoding_and_lengths(self):
        self.assertEqual(self.packet, b"RADAR_SET c581c3b364c5ba20322e34 746573742070617373\n")
        for ssid, pw in [("", "password"), ("Ł" * 17, "password"),
                         ("name", "a" * 64), ("name", "1234567"), ("name", "abcde\x00123")]:
            with self.assertRaises(setup.SetupError):
                setup.network_command(ssid, pw)
        self.assertLess(len(setup.network_command("a" * 32, "b" * 63)), 220)

    def test_wrong_device_gets_no_credentials(self):
        board = MockBoard([b"boot\r\n", b"RADAR_STATUS\n", b"RADAR_SAVED\n",
                           b"RADAR_WAITING?", b"RADAR_CONNECTING extra\n",
                           b"RADAR_READY http://example.org/\n"])
        with self.assertRaisesRegex(setup.SetupError, "No WiFi Radar reply"):
            board.exchange(self.packet)
        self.assertGreater(len(board.writes), 1)
        self.assertEqual(set(board.writes), {b"\nRADAR_STATUS\n"})

    def test_existing_connection_and_no_saved_network(self):
        for replies, expected in [([self.ready], self.url), ([b"RADAR_WAITING\n"], None),
                                  ([b"RADAR_CONNECTING\n", self.ready], self.url)]:
            board = MockBoard(replies)
            self.assertEqual(board.exchange()[1], expected)
            self.assertEqual(set(board.writes), {b"\nRADAR_STATUS\n"})

    def test_write_once_then_wait_for_new_address(self):
        board = MockBoard([b"RADAR_READY http://10.0.0.2/\n", b"RADAR_SAVED\r\n",
                           b"Booting...\n", b"RADAR_CONNECTING\n", self.ready])
        self.assertEqual(board.exchange(self.packet)[1], self.url)
        self.assertEqual(board.resets, 2)
        self.assertEqual(board.writes, [b"\nRADAR_STATUS\n", self.packet, b"\nRADAR_STATUS\n"])
        self.assertNotIn("test pass", repr(board.progress))
        self.assertNotIn("746573742070617373", repr(board.progress))

    def test_save_errors_and_join_timeout_never_resend(self):
        for reply, error in [(b"", "not confirmed"), (b"RADAR_INVALID\n", "rejected"),
                             (b"RADAR_WRITE_ERROR\n", "flash"), (b"RADAR_SAVED\n", "No address")]:
            board = MockBoard([b"RADAR_WAITING\n", reply])
            with self.assertRaisesRegex(setup.SetupError, error):
                board.exchange(self.packet)
            self.assertEqual(board.writes.count(self.packet), 1)

    def test_cancel_before_write(self):
        board = MockBoard([b"RADAR_WAITING\n"])
        board.cancelled = True
        with self.assertRaisesRegex(setup.SetupError, "Stopped"):
            board.exchange(self.packet)
        self.assertFalse(board.writes)

    def test_never_open_arbitrary_serial_text(self):
        for url in [b"file:///tmp", b"https://example.org/", b"http://10.1.1.1:8080/",
                    b"http://127.0.0.1/", b"http://0.0.0.0/", b"http://10.0.0.1@site/",
                    b"http://10.0.0.1/a/", b"http://10.0.0.\xff/"]:
            self.assertIsNone(setup.dashboard_url(b"RADAR_READY " + url))

    def test_port_in_use_is_actionable(self):
        events = queue.Queue()
        with patch.object(setup.serial, "Serial", side_effect=setup.serial.SerialException("private")):
            setup.run_usb("mock", self.packet, threading.Event(), events)
        kind, message = events.get_nowait()
        self.assertEqual(kind, "error")
        self.assertIn("serial monitor", message)
        self.assertNotIn("private", message)


if __name__ == "__main__":
    unittest.main()
