"""USB setup for Lolisoft WiFi Radar. No files or network requests are needed."""

import ipaddress
import queue
import threading
import time
import tkinter as tk
from tkinter import font, ttk
import webbrowser

import serial
from serial.tools import list_ports


class SetupError(Exception):
    """Only fixed, user-facing messages. Never echo device output or credentials."""


def network_command(ssid, password):
    name, key = ssid.encode("utf-8"), password.encode("utf-8")
    if not 1 <= len(name) <= 32 or b"\0" in name:
        raise SetupError("Enter a network name of 1–32 UTF-8 bytes.")
    if not 8 <= len(key) <= 63 or b"\0" in key:
        raise SetupError("Enter a password of 8–63 UTF-8 bytes for a secured network.")
    return f"RADAR_SET {name.hex()} {key.hex()}\n".encode("ascii")


def dashboard_url(line):
    """Only accept the exact URL format emitted by provision.c."""
    prefix = b"RADAR_READY http://"
    if not line.startswith(prefix) or not line.endswith(b"/"):
        return None
    try:
        ip = ipaddress.IPv4Address(line[len(prefix):-1].decode("ascii"))
    except ValueError:
        return None
    if ip.is_unspecified or ip.is_loopback or ip.is_multicast or ip.is_reserved:
        return None
    return f"http://{ip}/"


def exchange(board, packet, cancel, progress, clock=time.monotonic):
    """Check firmware, optionally save once, then wait for a fresh address."""
    def check_cancel():
        if cancel.is_set():
            raise SetupError("Stopped waiting. Use Check status to see the current connection.")

    def wait(seconds, saving=False, require_ip=False):
        deadline = clock() + seconds
        next_query = clock()
        while clock() < deadline:
            check_cancel()
            if not saving and clock() >= next_query:
                board.write(b"\nRADAR_STATUS\n")
                next_query = clock() + 1
            response = board.read_until(b"\n", 256)
            if not response.endswith(b"\n"):
                continue
            line = response.rstrip(b"\r\n")
            if saving:
                if line == b"RADAR_SAVED":
                    return line, None
                if line == b"RADAR_INVALID":
                    raise SetupError("The ESP32 rejected these details. Check both fields and retry.")
                if line == b"RADAR_WRITE_ERROR":
                    raise SetupError("The ESP32 could not save Wi-Fi to flash. Check its NVS partition.")
            else:
                url = dashboard_url(line)
                if url or (not require_ip and line in (b"RADAR_WAITING", b"RADAR_CONNECTING")):
                    return line, url
        if saving:
            raise SetupError("Save was not confirmed. Use Check status before trying again.")
        if require_ip:
            raise SetupError("No address yet. Check the 2.4 GHz network and password, then retry.")
        raise SetupError("No WiFi Radar reply. Check the firmware, USB-to-UART port and cable, then retry.")

    board.reset_input_buffer()
    progress("Checking for WiFi Radar firmware…")
    status, url = wait(8)
    if packet is not None:
        check_cancel()
        progress("Sending Wi-Fi details to the ESP32 over USB…")
        board.write(packet)
        wait(5, saving=True)
        progress("Saved on the ESP32. Waiting for it to restart and join Wi-Fi…")
        # Ignore the previous network's buffered replies during the reboot.
        cancel.wait(1.2)
        check_cancel()
        board.reset_input_buffer()
        _, url = wait(35, require_ip=True)
    elif status == b"RADAR_WAITING":
        return "Board found. Enter your 2.4 GHz network name and password to connect.", None
    elif status == b"RADAR_CONNECTING":
        progress("Board found. Waiting for Wi-Fi and a local address…")
        _, url = wait(15, require_ip=True)
    return f"Connected  ·  {url}", url


def run_usb(port, packet, cancel, events):
    """Run on a worker thread. Keep Tk and any device output out of this thread."""
    try:
        # Deassert the common DTR/RTS auto-reset lines before opening UART0.
        board = serial.Serial(port=None, baudrate=115200, timeout=0.2, write_timeout=1)
        board.port = port
        board.dtr = board.rts = False
        with board:
            message, url = exchange(board, packet, cancel, lambda msg: events.put(("progress", msg)))
        events.put(("complete", message, url))
    except SetupError as exc:
        events.put(("error", str(exc)))
    except (OSError, serial.SerialException):
        events.put(("error", "USB port unavailable. Close any serial monitor, reconnect the cable and refresh."))
    except Exception:
        events.put(("error", "USB setup stopped unexpectedly. Reconnect the board and try again."))


BG, SURFACE, EDGE = "#0a1015", "#131e26", "#25333e"
TEXT, MUTED, MINT, ALERT = "#f3f8f8", "#a9bac5", "#49ebbc", "#ffa492"


class SetupWindow:
    def __init__(self, root):
        self.root = root
        self.events = queue.Queue()
        self.cancel = threading.Event()
        self.ports = []
        self.url = None
        root.title("Wi-Fi setup  ·  Lolisoft WiFi Radar")
        root.configure(bg=BG)
        root.protocol("WM_DELETE_WINDOW", self.close)
        family = "DM Sans" if "DM Sans" in font.families(root) else "Segoe UI"
        normal, bold = (family, 10), (family, 10, "bold")
        style = ttk.Style(root)
        style.theme_use("clam")
        style.configure(".", font=normal, background=BG, foreground=TEXT)
        style.configure("TButton", font=bold, background=SURFACE, foreground=TEXT,
                        borderwidth=0, padding=(13, 9), focusthickness=1, focuscolor=MINT)
        style.map("TButton", background=[("disabled", SURFACE), ("active", EDGE)],
                  foreground=[("disabled", "#748797")])
        style.configure("Primary.TButton", background=MINT, foreground=BG, focuscolor=BG)
        style.map("Primary.TButton", background=[("disabled", EDGE), ("active", "#80f7cf")],
                  foreground=[("disabled", MUTED), ("!disabled", BG)])
        for control in ("TCombobox", "TEntry"):
            style.configure(control, fieldbackground=SURFACE, background=SURFACE,
                            bordercolor=EDGE, lightcolor=SURFACE, darkcolor=SURFACE,
                            insertcolor=TEXT, arrowcolor=TEXT, padding=8)
            style.map(control, fieldbackground=[("readonly", SURFACE), ("disabled", SURFACE)],
                      foreground=[("disabled", MUTED), ("readonly", TEXT)],
                      bordercolor=[("focus", MINT)])
        root.option_add("*TCombobox*Listbox.background", SURFACE)
        root.option_add("*TCombobox*Listbox.foreground", TEXT)
        root.option_add("*TCombobox*Listbox.selectBackground", EDGE)

        body = tk.Frame(root, bg=BG, padx=26, pady=23)
        body.pack(fill="both", expand=True)
        body.columnconfigure(0, weight=1)

        def label(row, text, face=bold, fg=TEXT, pady=(0, 6)):
            tk.Label(body, text=text, bg=BG, fg=fg, font=face, anchor="w").grid(
                row=row, column=0, columnspan=2, sticky="ew", pady=pady)

        def button(row, col, text, command, primary=False, **grid):
            widget = ttk.Button(body, text=text, command=command,
                                style="Primary.TButton" if primary else "TButton")
            widget.grid(row=row, column=col, sticky="ew", **grid)
            return widget

        label(0, "LOLISOFT   /   WIFI RADAR", (family, 9, "bold"), MINT)
        label(1, "Connect your ESP32", (family, 20, "bold"), pady=(1, 0))
        label(2, "Use the USB-to-UART port on a board flashed with WiFi Radar.", normal, MUTED, (3, 18))
        label(3, "USB port")
        self.port = ttk.Combobox(body, state="readonly", width=33, font=normal)
        self.port.grid(row=4, column=0, sticky="ew", padx=(0, 10))
        self.port.bind("<<ComboboxSelected>>", self.port_changed)
        self.refresh = button(4, 1, "Refresh", self.scan)
        label(5, "2.4 GHz network name", pady=(17, 6))
        self.name = ttk.Entry(body, font=normal)
        self.name.grid(row=6, column=0, sticky="ew", columnspan=2)
        label(7, "Wi-Fi password", pady=(14, 6))
        self.password = ttk.Entry(body, font=normal, show="•", exportselection=False)
        self.password.grid(row=8, column=0, sticky="ew", padx=(0, 10))
        self.reveal = button(8, 1, "Show", self.toggle_password)
        label(9, "Wi-Fi details go over USB and are saved only on the ESP32.", normal, MUTED, (7, 17))
        self.save = button(10, 0, "Save and connect", lambda: self.start(True), True, padx=(0, 10))
        self.check = button(10, 1, "Check status", lambda: self.start(False))
        self.message = tk.Label(body, text="", bg=SURFACE, fg=MUTED, font=normal,
                                wraplength=420, padx=13, pady=9, width=1, height=2, anchor="w", justify="left")
        self.message.grid(row=11, column=0, columnspan=2, sticky="ew", pady=(17, 0))
        self.message.bind("<Configure>", lambda e: self.message.configure(wraplength=max(120, e.width - 30)))
        self.action = button(12, 0, "Open dashboard", self.open_dashboard, True, columnspan=2, pady=(10, 0))
        self.action.grid_remove()
        root.update_idletasks()
        root.minsize(max(520, root.winfo_reqwidth() + 15),
                     root.winfo_reqheight() + self.action.winfo_reqheight() + 10)
        self.scan()
        root.after(100, self.poll)

    def note(self, message, color=MUTED):
        self.message.configure(text=message, fg=color)

    def scan(self):
        old = self.port.current()
        selected = self.ports[old].device if 0 <= old < len(self.ports) else None
        try:
            self.ports = sorted(list_ports.comports())
        except OSError:
            self.ports = []
        self.port.configure(values=[f"{p.device}   ·   {p.description}" for p in self.ports])
        if self.ports:
            self.port.current(next((i for i, p in enumerate(self.ports) if p.device == selected), 0))
        else:
            self.port.set("No ports detected")
        self.busy(False)
        self.port_changed()

    def port_changed(self, event=None):
        self.url = None
        self.action.grid_remove()
        if self.ports:
            self.note("Already set up? Check status to find your dashboard without changing Wi-Fi.")
        else:
            self.note("Connect a USB data cable and click Refresh to find your ESP32.", ALERT)

    def toggle_password(self):
        reveal = bool(self.password.cget("show"))
        self.password.configure(show="" if reveal else "•")
        self.reveal.configure(text="Hide" if reveal else "Show")

    def busy(self, active):
        for widget in (self.refresh, self.name, self.password, self.reveal):
            widget.configure(state="disabled" if active else "normal")
        self.port.configure(state="disabled" if active else "readonly")
        for widget in (self.check, self.save):
            widget.configure(state="disabled" if active or not self.ports else "normal")

    def start(self, save):
        idx = self.port.current()
        if idx < 0:
            self.note("Select the ESP32 USB port and retry.", ALERT)
            return
        try:
            packet = network_command(self.name.get(), self.password.get()) if save else None
        except SetupError as exc:
            self.note(str(exc), ALERT)
            return
        self.password.configure(show="•")
        self.reveal.configure(text="Show")
        self.busy(True)
        self.url = None
        self.cancel.clear()
        self.action.configure(text="Stop waiting", style="TButton", command=self.cancel.set)
        self.action.grid()
        self.note("Opening USB port…")
        threading.Thread(target=run_usb, args=(self.ports[idx].device, packet, self.cancel, self.events),
                         daemon=True).start()

    def poll(self):
        while not self.events.empty():
            kind, message, *result = self.events.get_nowait()
            if kind == "progress":
                self.note(message)
                continue
            self.busy(False)
            self.action.grid_remove()
            self.note(message, MINT if kind == "complete" else ALERT)
            if kind == "complete" and result[0]:
                self.url = result[0]
                self.password.delete(0, "end")
                self.action.configure(text="Open dashboard", style="Primary.TButton", command=self.open_dashboard)
                self.action.grid()
        self.root.after(100, self.poll)

    def open_dashboard(self):
        if self.url and not webbrowser.open(self.url):
            self.note(f"Open this address in your browser  ·  {self.url}", ALERT)

    def close(self):
        self.cancel.set()
        self.root.destroy()


if __name__ == "__main__":
    window = tk.Tk()
    SetupWindow(window)
    window.mainloop()
