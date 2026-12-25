# Lolisoft WiFi Radar

**Camera-free motion sensing with one ESP32 and a 2.4 GHz router.** The board measures Wi-Fi Channel State Information (CSI), detects movement and serves a local dashboard. No PC, broker, cloud account or internet service is needed during normal use.

**Version 2** tracks movement and lasting changes to the room separately. It can also compare new motion with examples of a walk and a moving object that you record in your room. A single Wi-Fi link cannot verify who or what moved, count people, locate targets or reliably detect a still person.

[Install firmware](#firmware-and-builds) · [Connect with a phone](#first-connection) · [Train the sensor](#teach-the-board-two-motion-patterns) · [Home Assistant](docs/MQTT.md) · [Release notes](docs/releases/v2.0.0.md)

![Dashboard preview with simulated signal activity](docs/dashboard.png)

## Get started

| What you have | Where to start |
| --- | --- |
| Just a browser | Open **lolisoft-wifi-radar-v2.0.0-demo.html** from the release assets for a self-contained simulation. |
| An ESP32-S3 or ESP32 with at least 4 MB of flash | Download **lolisoft-wifi-radar-v2.0.0.zip** from GitHub Releases. Extract it and follow the [flashing instructions](#firmware-and-builds). |
| An already configured board | [Open the dashboard](http://radar.local/) on the same LAN, or use the IP address shown during setup. |
| A Git checkout or GitHub source archive | [Build from source](#rebuild-from-source). The generated dashboard and flash images are distributed in the release ZIP. |

The ESP32-S3 is the hardware-tested target. The classic ESP32 build has been compiled and checked without a physical board. The onboard heatmap LED is available on compatible S3 boards. Other ESP32 families are outside this release.

## First connection

1. Power the flashed board from USB. Without saved credentials, it advertises an open Wi-Fi network named **Lolisoft Radar-XXXX**. The last four characters come from the board's Wi-Fi MAC address.
2. On your phone, join that network. Stay connected if your phone warns that it has no internet. Tap the sign-in notification if it appears. If the setup page does not open, enter **[http://192.168.4.1/](http://192.168.4.1/)** in your browser while joined to the ESP32.
3. Choose your **2.4 GHz** network from the list or select **Enter network manually**. Enter the password and choose **Connect ESP32**. The board saves the new network only after it obtains a local IP address. If it fails, check the password, router security and signal strength before retrying.
4. Save the address shown on the success page. The setup network closes about 12 seconds after a successful connection. Rejoin your home network and visit [radar.local](http://radar.local/) or the device's IP address.
5. Put the router and ESP32 on opposite sides of the area you care about. Keep both fixed and the area empty. Select **Calibrate** and wait for completion. Allow at least 12 seconds and 96 usable measurements. Movement during calibration can pause or restart it. Walk across the link, stop and compare the trace. Basic detection works before you record any examples.

![Phone setup page showing a sample Wi-Fi network](docs/wifi-setup.png)

### Change networks or recover access

- From the live dashboard, use **Wi-Fi → Start setup hotspot**. The dashboard shows its exact name and a button to stop it. A configured board closes the hotspot automatically after five minutes.
- If the previous router is unavailable, power up normally, wait a few seconds and hold **BOOT** (GPIO0) for four seconds. Release it and join the setup network. Holding BOOT during reset can enter the chip's download mode instead.
- For a private alternative on Windows, connect the USB-to-UART port and double-click **Set up Wi-Fi.cmd**. It uses Python 3, Tk and pyserial. Select your port and click **Check status** for the current address. Saving a secured network over USB writes directly to flash and reboots the ESP32.
- A configured board automatically retries its saved network. Reflashing these release files preserves the NVS partition, including network details and tuning.

**Privacy and access.** The setup network is open, limited to one client, and has no internet forwarding. HTTP carries the submitted password without encryption, so use it only in a private place or use USB. A new board without credentials keeps the setup network open until configured. Do not leave an unconfigured board unattended. Credentials reside in the board's ordinary NVS flash. The dashboard and API have no account login. Keep the ESP32 on a trusted LAN and do not forward its port to the internet. Use the sensor only where occupants agree to it.

## Read the dashboard

| What you see | How to interpret it |
| --- | --- |
| Motion detected | A sustained variation exceeded the learned noise level. People, pets, a fan, or moving objects can cause it. |
| No motion | The channel is relatively stable. Someone sitting still may be missed. |
| Recent movement | A timer stays active after motion ends. Its default is 30 seconds. |
| Room baseline | The scene score measures how far the current channel has shifted from the calibrated room. A stable shift above the limit for three seconds triggers **Scene changed**. A door or chair may have moved. Returning close to the baseline for three quiet seconds records a restoration. |
| Motion pattern | A walking or object match means the episode resembled examples from this room. Unfamiliar, weak or ambiguous motion can stay unclassified. |
| Sample quality | A 0–100 grade based on the recent sample rate, gaps between samples and calibration noise. Below 50 or with a gap over 300 ms, the link is unstable. |
| No CSI signal | A packet gap exceeded 1.2 seconds or the measured sample rate fell below 4 Hz. Check the router link before interpreting the room. |
| Device offline | The browser has lost telemetry. It retries without generating substitute data. |

The activity score runs from 0 to 100. It measures relative channel variation and has no distance or probability units. The sweeping radar displays the activity of **24 frequency bands**. Its dots and angles do not show where anyone is. The heatmap shows the same bands over the last minute, with older readings on the left. Press or hover over a cell to inspect the band, score and age. Dark gaps mean readings were unavailable. Drag the router and ESP32 symbols on the room diagram to record their placement in this browser.

The room name defaults to **Living room**. Select the pencil to rename it. Set sensitivity from 1 to 100 or change the recent-motion hold from 5 to 120 seconds in **Settings**. Defaults are 65 and 30 seconds. Raising sensitivity lowers the detection threshold. Try small adjustments after an empty-room calibration. Check for false alarms from doors, moving curtains or fans.

Use **Settings → Signal diagnostics** to inspect the bands, accepted samples and skipped frames. Some skips are normal because the detector limits how often it processes frames. If quality stays low, check that the gateway answers pings, improve the 2.4 GHz link and recalibrate in a quiet room. A strong Wi-Fi signal alone does not guarantee consistent samples.

### Teach the board two motion patterns

1. Calibrate with the area empty. Wait for stable sample quality of at least 60. Leave your phone still and open **Training**.
2. Select **Record a walk**. After the three-second countdown, walk across the link once at a normal pace. Stop and stay still for the remainder of the eight-second recording.
3. Select **Record an object** and repeat one distinct action such as swinging a door. Keep your body out of the link as much as possible and let the object settle. A person moving a chair may dominate the signal.
4. Collect **at least three accepted examples of each**. Retry weak recordings with a clearer, longer movement. For a poor signal, fix the link first. **Cancel recording** discards the current attempt.
5. Try a fresh walk and a fresh object movement without recording. Check **Overview → Motion pattern** and the **Event log**. Also try an unrelated movement. Compare repeated results before using a match in an automation.

The board stores up to six numerical summaries per group in flash. Each additional example replaces the oldest in that group. The summaries describe timing, strength and how activity spreads across bands. Raw CSI recordings are not saved. A live match can change when the motion ends, then remains visible for up to three seconds. Similarity describes how closely the motion resembles your examples. A score of 90 does not mean a 90% chance that a person moved.

Examples survive a restart and recalibration. Changing access point or channel suspends matching and recording until you return to the original link or choose **Clear examples**. A mesh network can change access points even if the network name stays the same. If you move either device or permanently rearrange the room, clear the examples, recalibrate and retrain.

### Read the event log

**Event log** shows motion episodes, total time in motion, scene changes and uptime since boot. A scene can remain changed through multiple walks. Each episode has a peak and duration, and motion can carry a pattern match. Packet gaps or recalibration can interrupt an episode without recording a false stop. The log also records calibration, signal loss and recovery.

The board holds the latest **24 transitions** and about a minute of signal samples in RAM. The browser caches up to 500 observed events per origin and estimates event times using the device uptime and browser clock. Keep the tab open to capture more than the board's buffer. Use **Event log → Export CSV** to save the filtered history with UTC times, peaks, durations, pattern labels, interruptions and data source. Signal charts cover the last 1, 5 or 15 minutes. Longer traces fill while the page is open.

### Use the ESP32-S3 heatmap LED

In **Settings → Heatmap LED**, choose the onboard RGB LED pin and brightness, then select **Save LED**. These settings survive a restart. The default is **GPIO48 at 25%**. Espressif documents GPIO48 on the original DevKitC-1 and GPIO38 on v1.1 in its [ESP32-S3-DevKitC-1 revision guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html). Other boards can differ. Check the board schematic for a compatible WS2812-style LED. The classic ESP32 build disables this feature.

- **Test RGB** cycles red, green and blue for 1.5 seconds each. Verify the colors on the board. The dashboard can report a successful transmission even if the pin is wrong. If the LED stays dark, check the board revision and save the correct pin before retesting.
- **Blue → teal → green → amber → red** shows the smoothed average of the six most active bands, from quiet to strong. This can differ from the overall motion score.
- **Pulsing purple** indicates calibration. **Dim pulsing amber** means the board is waiting for data.
- Set brightness to **0%** to turn the LED off. An explicit test still runs at 25% when off, or at least 20% when enabled.

## Firmware and builds

The release ZIP contains the dashboard, source, tools and ready-to-flash images for both chips in `release/`. Compare the ZIP's SHA-256 hash with `SHA256SUMS.txt` before extracting. On Windows, use `Get-FileHash .\lolisoft-wifi-radar-v2.0.0.zip -Algorithm SHA256`. The 4 MB partition layout also fits boards with 16 MB. PSRAM is optional.

Install [uv](https://docs.astral.sh/uv/getting-started/installation/) and connect the board with a USB data cable. On a dual-port ESP32-S3, use the port marked **COM** or **UART**. Replace `COM3` below with the serial port for your board. These commands overwrite the installed application, bootloader and partition table. Keep a backup of anything you need before flashing a board running different firmware.

```powershell
# From the project root, choose ONE target.
uv run --with esptool==5.7.0 tools/flash.py --chip esp32s3 --port COM3
uv run --with esptool==5.7.0 tools/flash.py --chip esp32 --port COM3
```

The flasher checks the three binaries against their SHA-256 manifest, then calls Espressif's esptool. To install the optional USB setup tool dependency, run `py -3 -m pip install pyserial`.

### Rebuild from source

Use the ESP-IDF 5.5 environment. If the build tools reject a path with spaces, copy the firmware folder to a path such as `C:\Dev\radar` before building. Run the packer in the original project whenever the web assets change, then copy the updated firmware. The component manager downloads Espressif mDNS 1.8.2 on the first build.

```powershell
python tools/pack.py
Set-Location firmware
idf.py set-target esp32s3
idf.py build
idf.py -p COM3 flash monitor
```

For a classic ESP32, use `idf.py set-target esp32`. The repository also includes PlatformIO environments `esp32s3` and `esp32` in `firmware/platformio.ini`. Native ESP-IDF 5.5 produced the included images. Any credentials compiled using the optional `firmware/src/secrets.h` are embedded in the resulting binaries. Keep customized builds private.

## How it works

The ESP32 requests ping replies from its gateway about 20 times per second. It filters radio frames for the associated access point, queues the HT20 legacy training field, and computes normalized amplitudes from 48 usable carriers. Neighboring pairs form 24 bands. The algorithm discards DC, edge carriers and potentially invalid first bytes. It uses a median filter, compensates for shared gain changes and excludes the two largest band deviations when comparing fast and slow averages against the calibrated noise floor.

Motion requires at least three active bands and three samples above threshold spanning at least 120 ms. It releases after 700 ms of lower activity. A separate comparison with the calibrated baseline measures lasting changes. A gap over 300 ms resets the motion filters. A gap over 1.2 seconds or a rate below 4 Hz triggers fresh calibration on recovery. Do not rely on this experimental sensor for safety or security decisions.

The design follows Espressif's [single-board router CSI example](https://github.com/espressif/esp-csi#41-get-router-csi) and [Wi-Fi CSI data layout](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-guides/wifi.html#wi-fi-channel-state-information). The detector and dashboard are implemented in this project.

## Local API and tests

| Interface | Purpose |
| --- | --- |
| `GET /api/status` | Read a v2 JSON snapshot with uptime, state, activity, threshold, RSSI, rate, bands, quality, scene, counters, training, LED and recent events. |
| `GET /api/history` | Read `session` and up to 120 `points` ordered oldest first at roughly 500 ms intervals. Each point is `[uptime_ms, activity, rssi_dBm, samples_per_second]`. Activity −1 or RSSI 0 indicates an unavailable value. The parallel `heat` array has 24 band scores per point, or `null` during gaps. |
| `WS /ws` | Get a snapshot approximately four times per second. The browser falls back to HTTP polling. |
| `POST /api/calibrate` | Send `{}` to start a new baseline. |
| `POST /api/settings` | Send `{"sensitivity":65,"hold":30}` to save both settings. |
| `POST /api/train` | Send `{"action":"human"}` or `{"action":"object"}` to begin the countdown. Use `{"action":"cancel"}` to stop an attempt or `{"action":"reset"}` to erase both groups. Monitor `training.result` for the outcome. |
| `POST /api/led` | Send `{"pin":48,"brightness":25}` to save the pin (38 or 48) and brightness (0–100), or `{"test":true}` to start the RGB test. |
| `POST /api/setup/start`, `POST /api/setup/stop` | Send `{}` on the normal LAN to open or close setup. |
| `GET /api/setup/status`, `GET /api/setup/scan`, `POST /api/setup/wifi` | Available only through the setup hotspot. The Wi-Fi form submits an SSID and password as JSON. |

POST requests require `Content-Type: application/json`. Browser requests and WebSockets require a matching origin. Use the board IP or `radar.local` on the LAN. A malformed dashboard command returns HTTP 400. An unavailable action, such as training before calibration or testing an unsupported LED, returns 409. See [MQTT and Home Assistant](docs/MQTT.md) for the optional eight-entity local broker integration. It is disabled in the supplied images.

### Snapshot fields for `/api/status` and `/ws`

| Fields | Interpretation |
| --- | --- |
| `state`, `presence`, `sceneChanged`, `sceneScore` | State is `calibrating`, `no_signal`, `motion`, `changed` or `idle`. Check the separate scene flag even during motion. Presence is the recent-motion timer. |
| `quality`, `unstable`, `pps`, `activeBands`, `bins`, `calibrationSamples`, `accepted`, `skipped` | Link diagnostics, active band count, 24 band values, calibration progress in samples and frame counters. |
| `stats` | `motions` and `changes` count starts. `motionMs` includes the current `activeMs`. Subtract `lastMotion` from `uptime` for the age in ms. It is null until first motion. |
| `training` | `human` and `object` counts, `ready`, `mismatch`, `result`, `target`, `prepMs`, `progress`, `match` and `similarity`. Matches are `human`, `object` or `unknown`. |
| `led` | `supported`, `ok`, `testing`, `mode`, `pin`, `brightness`, `heat` and unscaled `red`, `green`, `blue` values. |
| `session`, `events` | Newest first. Update each record by boot session and event `id` as `peak`, `duration`, `match` and `interrupted` can change. Event `at` is uptime in ms and `duration` is in ms. |

Event `type` pairs are `motion` / `idle`, `changed` / `restored`, `calibrating` / `calibrated` and `no_signal` / `recovered`. An interrupted episode may lack a closing event. Count starts to avoid counting the same movement twice.

### Checks and tests

```powershell
uv run tools/check_device.py http://radar.local/
python -B -m unittest discover -s tests -p 'test_*.py'
uv run --with playwright tests/dashboard_test.py
uv run --with playwright tests/advanced_ui_test.py
uv run --with playwright tests/portal_test.py
```

Only `tools/check_device.py` in the commands above needs a live board. The browser tests use Chromium or Edge. On a fresh machine, run `uv run --with playwright playwright install chromium` if needed. The C tests in `tests/detector_test.c`, `tests/pattern_test.c` and `tests/activity_log_test.c` include host compiler commands. They exercise synthetic traces, gain and phase changes, outliers, sparse samples, timer rollover, pattern matching and event transitions. Test the physical setup separately with an empty room, a walk across the link and a moving object.

## License and releases

The original project code is available under the [MIT License](LICENSE). See [third-party notices](docs/THIRD_PARTY.md) for DM Sans, ESP-IDF and the libraries included in the firmware. Maintainers can follow the [release checklist](docs/RELEASING.md) to build the ZIP and verify both targets.
