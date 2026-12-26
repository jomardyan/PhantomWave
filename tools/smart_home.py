"""Choose a WiFi Radar firmware profile or start the local Matter companion."""
import ipaddress
from pathlib import Path
import re
import shutil
import subprocess
import sys

from serial.tools import list_ports


ROOT = Path(__file__).resolve().parents[1]
BOARDS = {
    "1": ("TTGO T-Display (classic ESP32)", "ttgo", "esp32"),
    "2": ("ESP32-C3 Super Mini OLED", "c3", "esp32c3"),
}
LOCAL_NETS = tuple(map(ipaddress.IPv4Network, ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")))


class SetupError(Exception):
    """An actionable message for the person running the installer."""


def radar_url(text):
    """Pass only a canonical local IPv4 URL to npm, including on Windows."""
    match = re.fullmatch(r"(?:http://)?([0-9.]+)/?", text.strip(), re.IGNORECASE)
    if match:
        try:
            ip = ipaddress.IPv4Address(match.group(1))
        except ValueError:
            pass
        else:
            if any(ip in net for net in LOCAL_NETS):
                return f"http://{ip}/"
    raise SetupError("Use the radar's private IPv4 address, for example 192.168.1.25.")


def choose(prompt):
    answer = input(prompt).strip()
    if not answer:
        raise EOFError
    return answer


def install(homekit):
    for number, (name, _, _) in BOARDS.items():
        print(f"  {number}  {name}")
    board = choose("Which board? ")
    if board not in BOARDS:
        raise SetupError("Choose board 1 or 2.")
    name, model, chip = BOARDS[board]
    profiles = ROOT / "profiles"
    if not profiles.is_dir():
        profiles = ROOT / "dist" / "smart-home" / "profiles"
    profile = profiles / (model + "-homekit" if homekit else model)
    flash = profile / "tools" / "flash.py"
    if not (flash.is_file() and flash.with_name("targets.py").is_file()
            and (profile / "release" / chip / "sha256.txt").is_file()):
        raise SetupError(f"Missing {profile.name} firmware. Extract the full Smart Home package "
                         "or build the profiles first using docs/SMART_HOME.md.")

    ports = sorted(list_ports.comports(), key=lambda p: p.device)
    if not ports:
        raise SetupError("No serial ports found. Connect the board with a USB data cable and retry.")
    for index, port in enumerate(ports, 1):
        print(f"  {index}  {port.device}  {port.description}")
    selection = choose("Enter your board's port number or device name: ")
    port = next((p.device for i, p in enumerate(ports, 1)
                 if selection == str(i) or selection.casefold() == p.device.casefold()), None)
    if not port:
        raise SetupError("Choose a port from the list. Nothing was written.")
    mode = "Apple Home (DIY HomeKit)" if homekit else "standalone WiFi Radar"
    print(f"Install {mode} on {name} via {port}?")
    print("Flashing will replace the bootloader, partition table and firmware. "
          "Back up any data you need and close the serial monitor.")
    if input("Type FLASH to proceed, or press Enter to cancel: ").strip() != "FLASH":
        print("Canceled. Nothing was written.")
        return
    subprocess.run([sys.executable, "-B", str(flash), "--chip", chip, "--port", port,
                    "--baud", "460800"], check=True)
    print("Firmware installed. Follow the board's display to join 2.4 GHz Wi-Fi, "
          "then open the displayed IP address for the local dashboard.")
    if homekit:
        print("Hold the lower button (GPIO35) for 2 seconds with USB on the left."
              if model == "ttgo" else "Tap BOOT on the ESP32-C3.")
        print("In Apple Home, tap + > Add Accessory > More Options. Select WiFi Radar. "
              "This DIY sensor is uncertified. Choose Add Anyway for your radar, "
              "then enter the 8 digits shown on the board.")


def matter(google):
    print("This companion works with existing WiFi Radar firmware, including HomeKit. "
          "It does not flash the board. Keep this computer running on the radar's network.")
    if google:
        print("Google Home requires a compatible Matter hub. Developer and test account "
              "restrictions apply to this DIY device. See docs/SMART_HOME.md.")
    else:
        print("Tuya / Smart Life support is experimental. A compatible Tuya Matter hub is "
              "needed for automations and remote access. The app may reject a DIY device.")
    folder = ROOT / "tools" / "matter"
    if not all((folder / f).is_file() for f in ("package.json", "package-lock.json", "radar.js")):
        raise SetupError("Missing Matter companion files. See docs/SMART_HOME.md.")
    node = shutil.which("node")
    npm = shutil.which("npm.cmd" if sys.platform == "win32" else "npm")
    if not node or not npm:
        raise SetupError("Install Node.js 22.13 or newer with npm, then restart this terminal.")
    version = subprocess.check_output([node, "--version"], text=True).strip()
    match = re.fullmatch(r"v(\d+)\.(\d+)\.\d+", version)
    if not match or tuple(map(int, match.groups())) < (22, 13):
        raise SetupError("Update Node.js to 22.13 or newer and retry.")
    print("Starting the companion installs its locked npm dependencies. "
          "Leave this window open while you use Matter.")
    url = radar_url(choose("Enter the radar's local IP address to start: "))
    subprocess.run([npm, "ci", "--ignore-scripts", "--no-fund", "--no-audit"], cwd=folder, check=True)
    subprocess.run([npm, "start", "--", url], cwd=folder, check=True)


def main():
    print("""WiFi Radar smart home setup
  1  Apple Home     DIY HomeKit sensor on the board (flash firmware)
  2  Google Home    Matter companion on this computer
  3  Tuya / Smart Life    Experimental Matter companion on this computer
  4  Standalone local radar (flash firmware)
Press Enter without a choice to cancel.""")
    try:
        mode = choose("Choose 1 to 4: ")
        if mode in ("1", "4"):
            install(mode == "1")
        elif mode in ("2", "3"):
            matter(mode == "2")
        else:
            raise SetupError("Choose 1, 2, 3 or 4.")
    except (EOFError, KeyboardInterrupt):
        print("\nCanceled.")
    except SetupError as exc:
        print(exc)
        return 1
    except (OSError, subprocess.CalledProcessError) as exc:
        print(f"Setup stopped. Check the message above and docs/SMART_HOME.md.\n{exc}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
