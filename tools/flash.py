"""Flash a verified release via esptool 5. Use --port and --chip explicitly."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import sys

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--chip", required=True, choices=["esp32s3", "esp32"])
    parser.add_argument("--port", required=True)
    parser.add_argument("--baud", type=int, default=460800)
    args = parser.parse_args()
    base = Path(__file__).resolve().parents[1] / "release" / args.chip
    if not (base / "sha256.txt").is_file():
        raise SystemExit("No firmware package found. Extract the named release ZIP from GitHub Releases "
                         "or follow the source build instructions in README.md.")
    try:
        manifest = {n: h for h, n in (line.split() for line in (base / "sha256.txt").read_text().splitlines())}
        for path in ["bootloader.bin", "partition-table.bin", "lolisoft_radar.bin"]:
            if hashlib.sha256((base / path).read_bytes()).hexdigest() != manifest[path]:
                raise SystemExit(f"Checksum mismatch in {path}. Flash canceled.")
    except (OSError, KeyError, ValueError) as exc:
        raise SystemExit(f"Cannot verify firmware. Flash canceled. {exc}") from exc
    s3 = args.chip == "esp32s3"
    subprocess.run([
        sys.executable, "-m", "esptool", "--chip", args.chip, "--port", args.port,
        "-b", str(args.baud), "write-flash", "--flash-mode", "dio",
        "--flash-freq", "80m" if s3 else "40m", "--flash-size", "4MB",
        "0x0" if s3 else "0x1000", "bootloader.bin", "0x8000", "partition-table.bin",
        "0x10000", "lolisoft_radar.bin",
    ], cwd=base, check=True)

if __name__ == "__main__":
    main()
