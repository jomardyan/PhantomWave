# Preparing a release

Use a fresh Git checkout at a path without spaces and a clean ESP-IDF v5.5 toolchain. A release must have no `firmware/src/secrets.h`. Never distribute a private build, an NVS image or a device flash dump. The packaging script checks the files and application metadata, but cannot prove that arbitrary binaries contain no credentials.

## GitHub repository description and topics

Suggested text for the repository’s **About** field

> Detect motion with one ESP32 and a 2.4 GHz router using Wi-Fi CSI. Includes a local web dashboard, activity heatmap and optional Home Assistant integration over MQTT.

Suggested topics

`esp32` · `esp32-s2` · `esp32-s3` · `esp32-c3` · `esp32-c6` · `esp-idf` · `wifi-csi` · `wifi-sensing` · `channel-state-information` · `motion-detection` · `home-assistant` · `mqtt` · `home-automation` · `websocket` · `heatmap`

## 1. Prepare and test

- Set `firmware/version.txt` to the new semantic version, update the README asset names and write `docs/releases/vX.Y.Z.md`. The app descriptor and dashboard API both use this version.
- Review third-party notices when dependencies change. Keep screenshots synthetic. Review the staged diff and commit the source.
- To refresh the README screenshots, including `docs/sensors.png`, run `uv run --with playwright tools/screenshots.py`. It opens the local demo and a simulated provisioning portal. No ESP32 connection is needed.
- Open the packed demo offline. Check **ⓘ** tips with hover, keyboard focus and touch. Open **?** from a Signal Lab tool, check the current topic appears first, search for **calibration**, follow **Open page** where available and verify **Escape** dismisses help.
- Run the [local checks](#local-validation-commands) and review CI results when available. Check the detector, event log, pattern matcher, USB setup, browser flows and all five ESP-IDF targets.

## 2. Build from the repository root

Use a separate SDK configuration and build directory for each chip. Run the following in an activated ESP-IDF 5.5 shell with toolchains for all five targets. If Python 3 is named `python3`, use that command instead of `python`.

```sh
python tools/pack.py
cd firmware
idf.py -B build-esp32 -D IDF_TARGET=esp32 -D SDKCONFIG=sdkconfig.esp32 build
idf.py -B build-esp32s2 -D IDF_TARGET=esp32s2 -D SDKCONFIG=sdkconfig.esp32s2 build
idf.py -B build-esp32s3 -D IDF_TARGET=esp32s3 -D SDKCONFIG=sdkconfig.esp32s3 build
idf.py -B build-esp32c3 -D IDF_TARGET=esp32c3 -D SDKCONFIG=sdkconfig.esp32c3 build
idf.py -B build-esp32c6 -D IDF_TARGET=esp32c6 -D SDKCONFIG=sdkconfig.esp32c6 build
cd ..
python tools/release.py --esp32 firmware/build-esp32 --esp32s2 firmware/build-esp32s2 --esp32s3 firmware/build-esp32s3 --esp32c3 firmware/build-esp32c3 --esp32c6 firmware/build-esp32c6
```

Packaging requires a clean, committed checkout and all five build directories. It checks each build’s source, version, chip, flash layout, image digest and dashboard. Each `release/<chip>/` directory contains the bootloader, partition table, application, `manifest.json` and `sha256.txt`. To validate a subset without packaging, use `python tools/release.py --check-only --esp32s3 firmware/build-esp32s3` with the desired target flags.

Verify both checksums from `dist/vX.Y.Z/` with `sha256sum -c SHA256SUMS.txt`, or compare them with `Get-FileHash` in PowerShell. Extract the ZIP to an empty folder and check the installer and offline preview.

Record which [targets](GUIDE.md#board-compatibility) were tested on hardware. Use `tools/flash.py` with explicit `--chip` and `--port` values for each test board. Check Wi-Fi setup, BOOT recovery, reconnect, calibration, sample flow and motion. Test the RGB LED on compatible ESP32-S3 boards only. For ESP32-C6, verify 802.11n HT20 operation and record the sample rate during a quiet baseline and a walk. Use `uv run tools/check_device.py http://radar.local/` to check the live interfaces.

Open **System** on the test board. Check that `GET /api/system` runs about once a second while visible, stops on **Pause** or when hidden and restarts on **Resume**. Allow two samples for CPU estimates. Check how the page handles unavailable metrics. Use **Download report** and verify that the JSON contains a system snapshot and recent numeric samples without credentials.

## 3. Stage a draft on GitHub

After reviewing the intended repository and visibility, push the reviewed commit and its annotated tag. The version must match `firmware/version.txt`. Skip tag creation if the correct tag already exists. The following example assumes a configured `origin` and an authenticated GitHub CLI.

```sh
git tag -a v3.3.0 -m "Lolisoft WiFi Radar v3.3.0"
git push origin main refs/tags/v3.3.0
gh release create v3.3.0 --draft --verify-tag --title "Lolisoft WiFi Radar v3.3.0" --notes-file docs/releases/v3.3.0.md dist/v3.3.0/lolisoft-wifi-radar-v3.3.0.zip dist/v3.3.0/lolisoft-wifi-radar-v3.3.0-demo.html dist/v3.3.0/SHA256SUMS.txt
```

Review the assets, target commit, notes and hardware limitations in the draft before publishing. See the [GitHub CLI release command](https://cli.github.com/manual/gh_release_create) for the draft and tag options.

## Local validation commands

```powershell
python tools/pack.py
uv run tools/check_device.py http://radar.local/
python -B -m unittest discover -s tests -p 'test_*.py'
uv run --with playwright tests/dashboard_test.py
uv run --with playwright tests/advanced_ui_test.py
uv run --with playwright tests/help_ui_test.py
uv run --with playwright tests/system_ui_test.py
uv run --with playwright tests/sensors_ui_test.py
uv run --with playwright tests/portal_test.py
uv run --with playwright tests/lab_ui_test.py
uv run --with playwright tests/signatures_ui_test.py
uv run --with playwright tests/spatial_test.py
uv run --with playwright tests/visuals_test.py
```

Only `tools/check_device.py` in the commands above needs a live board. The browser tests use Chromium or Edge. On a fresh machine, run `uv run --with playwright playwright install chromium` if needed. See the host compiler commands in `.github/workflows/ci.yml` for CSI frame conversion, CPU meter, detector, pattern, activity log, signatures and Signal Lab tests. They exercise carrier order, HT20 frame lengths, synthetic traces, gain and phase changes, outliers, sparse samples, timer rollover, pattern matching and event transitions. Test the physical setup separately with an empty room, a walk across the link and a moving object.
