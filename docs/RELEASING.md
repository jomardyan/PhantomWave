# Preparing a release

Use a fresh Git checkout at a path without spaces and a clean ESP-IDF v5.5 toolchain. A release must have no `firmware/src/secrets.h`. Never distribute a private build, an NVS image or a device flash dump. The packaging script checks the files and application metadata, but cannot prove that arbitrary binaries contain no credentials.

## GitHub repository description and topics

Suggested text for the repository’s **About** field

> Detect motion with one ESP32 and a 2.4 GHz router using Wi-Fi CSI. Includes a local web dashboard, activity heatmap and optional Home Assistant integration over MQTT.

Suggested topics

`esp32` · `esp32-s3` · `esp-idf` · `wifi-csi` · `wifi-sensing` · `channel-state-information` · `motion-detection` · `home-assistant` · `mqtt` · `home-automation` · `websocket` · `heatmap`

## 1. Prepare and test

- Set `firmware/version.txt` to the new semantic version, update the README asset names and write `docs/releases/vX.Y.Z.md`. The app descriptor and dashboard API both use this version.
- Review third-party notices when dependencies change. Keep screenshots synthetic. Review the staged diff and commit the source.
- To refresh all thirteen README screenshots, including `docs/system.png`, run `uv run --with playwright tools/screenshots.py`. It opens the local demo and a simulated provisioning portal. No ESP32 connection is needed.
- Open the packed demo offline. Check **ⓘ** tips with hover, keyboard focus and touch. Open **?** from a Signal Lab tool, check the current topic appears first, search for **calibration**, follow **Open page** where available and verify **Escape** dismisses help.
- Run the [local checks](#local-validation-commands) and wait for CI when available. The CI jobs build both chips and exercise the detector, event log, pattern matcher, USB setup and browser flows.

## 2. Build from the repository root

Use a separate SDK configuration and build directory for each chip. Run the following in an activated ESP-IDF shell. If Python 3 is named `python3`, use that command instead of `python`.

```sh
python tools/pack.py
cd firmware
idf.py -B build-esp32s3 -D IDF_TARGET=esp32s3 -D SDKCONFIG=sdkconfig.esp32s3 build
idf.py -B build-esp32 -D IDF_TARGET=esp32 -D SDKCONFIG=sdkconfig.esp32 build
cd ..
python tools/release.py --esp32s3 firmware/build-esp32s3 --esp32 firmware/build-esp32
```

The packaging step expects a clean, committed checkout. It checks each build's project directory, version, chip, flash settings, image digest and dashboard. Only the bootloader, partition table and application for each target go into the installer. To check a single build, use `python tools/release.py --check-only --esp32s3 firmware/build-esp32s3`.

Verify both checksums from `dist/vX.Y.Z/` with `sha256sum -c SHA256SUMS.txt`, or compare them with `Get-FileHash` in PowerShell. Extract the ZIP to an empty folder and check the installer and offline preview. Record which targets were actually tested on hardware. On a test board, confirm calibration, sample flow, motion, LED operation, Wi-Fi setup and reconnect. Use `uv run tools/check_device.py http://radar.local/` to check the live interfaces.

Open **System** on the test board. Check that `GET /api/system` runs about once a second while visible, stops on **Pause** or when hidden and restarts on **Resume**. Allow two samples for CPU estimates. Check how the page handles unavailable metrics. Use **Download report** and verify that the JSON contains a system snapshot and recent numeric samples without credentials.

## 3. Stage a draft on GitHub

After reviewing the intended repository and visibility, push the reviewed commit and its annotated tag. The version must match `firmware/version.txt`. Skip tag creation if the correct tag already exists. The following example assumes a configured `origin` and an authenticated GitHub CLI.

```sh
git tag -a v3.2.0 -m "Lolisoft WiFi Radar v3.2.0"
git push origin main refs/tags/v3.2.0
gh release create v3.2.0 --draft --verify-tag --title "Lolisoft WiFi Radar v3.2.0" --notes-file docs/releases/v3.2.0.md dist/v3.2.0/lolisoft-wifi-radar-v3.2.0.zip dist/v3.2.0/lolisoft-wifi-radar-v3.2.0-demo.html dist/v3.2.0/SHA256SUMS.txt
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
uv run --with playwright tests/portal_test.py
uv run --with playwright tests/lab_ui_test.py
uv run --with playwright tests/signatures_ui_test.py
uv run --with playwright tests/spatial_test.py
uv run --with playwright tests/visuals_test.py
```

Only `tools/check_device.py` in the commands above needs a live board. The browser tests use Chromium or Edge. On a fresh machine, run `uv run --with playwright playwright install chromium` if needed. See the host compiler commands in `.github/workflows/ci.yml` for detector, pattern, activity log, signatures and Signal Lab tests. They exercise synthetic traces, gain and phase changes, outliers, sparse samples, timer rollover, pattern matching and event transitions. Test the physical setup separately with an empty room, a walk across the link and a moving object.
