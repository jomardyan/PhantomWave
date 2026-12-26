# Lolisoft WiFi Radar — ESP32 Wi-Fi CSI Motion Detection

Build a **camera-free motion sensor** with one [ESP32 board](#compatible-esp32-boards) and your existing 2.4 GHz router. Lolisoft WiFi Radar uses Wi-Fi Channel State Information (CSI) to detect movement, measure lasting changes in a room and display activity in a local web dashboard.

[Quick start](#quick-start) · [Sensors](#sensors-and-gpio) · [Appearance and help](#dashboard-appearance-and-help) · [Signal Lab](#signal-lab) · [Heatmap and placement](#wi-fi-csi-heatmap-and-router-placement) · [Motion training](#train-the-sensor-to-compare-walking-and-object-movement) · [System](#esp32-system-monitor) · [Smart home](#smart-home) · [Home Assistant](#home-assistant-mqtt-and-local-api) · [Release notes](docs/releases/v3.4.0.md) · [MIT license](LICENSE)

![Lolisoft WiFi Radar dashboard showing a motion event, signal activity above the threshold, a walking match and Wi-Fi sample quality](docs/dashboard.png)

*All screenshots use simulated data. In this example the activity score reaches 71, above the motion threshold of 38. The walking match shows how closely the signal resembles a saved example.*

## Quick start

**Try the dashboard without hardware.** From a Git checkout, run `python tools/pack.py` and open `WiFi Radar.html` in a browser. Choose **Sensors** to configure simulated modules or **Lab** to explore the ten Wi-Fi experiments. Use **?** for the offline guide. The standalone preview in a packaged release is `lolisoft-wifi-radar-v3.4.0-demo.html`.

### Compatible ESP32 boards

Use a board with **at least 4 MiB of standard DIO flash**, a USB data cable and a **2.4 GHz router that answers pings**. Once configured, the board runs without a PC, cloud service or internet connection.

| Chip | Firmware target (`--chip`) | Verification |
| --- | --- | --- |
| ESP32-S3, including WROOM-1 | `esp32s3` | Tested on hardware, including motion sensing, dashboard and onboard RGB |
| Dual-core ESP32, including WROOM-32 | `esp32` | Built and image checked |
| [TTGO T-Display V1.1](docs/GUIDE.md#ttgo-t-display-v11) | `esp32` with `ttgo.defaults` | Color display, page switching, Wi-Fi setup, live CSI and dashboard verified on hardware |
| ESP32-S2 | `esp32s2` | Built and image checked |
| ESP32-C3, including [Super Mini OLED 0.42″](docs/GUIDE.md#esp32-c3-super-mini-oled) | `esp32c3` | Boot, setup hotspot and all four lines of the OLED setup screen verified on Super Mini |
| ESP32-C6 | `esp32c6` | Experimental build verified. Requires 802.11n HT20 frames |

Motion sensing has been tested on ESP32-S3 and TTGO T-Display V1.1 hardware. The ESP32-S3 firmware drives an onboard WS2812-style RGB LED on GPIO48 or GPIO38. All five targets use the same dashboard. See [board compatibility](docs/GUIDE.md#board-compatibility) for the ESP32-C6 caveat and unsupported chips.

**ESP32-C3 Super Mini OLED** support is available in [builds from this source](#rebuild-from-source). The existing v3.4.0 release predates it. The C3 firmware checks for the 72×40 display on GPIO5 and GPIO6 at startup. It shows the setup network, dashboard IP, calibration progress, motion and signal strength.

**TTGO T-Display V1.1** has a [separate build profile](docs/GUIDE.md#ttgo-t-display-v11) for its color screen and two buttons. It shows Wi-Fi setup, a live motion graph, a 24-band heatmap and event counts. The standard ESP32 image leaves the display off.

### Flash the ESP32 firmware

1. Check [GitHub Releases](https://github.com/jomardyan/PhantomWave/releases) for **`lolisoft-wifi-radar-v3.4.0.zip`** with all five firmware builds. If the named ZIP is unavailable or you downloaded a source archive, follow the [source build instructions](#rebuild-from-source).
2. Compare the ZIP’s SHA-256 hash with `SHA256SUMS.txt` and extract it. On Windows, use `Get-FileHash .\lolisoft-wifi-radar-v3.4.0.zip -Algorithm SHA256`.
3. Install [uv](https://docs.astral.sh/uv/getting-started/installation/) and connect the board. On dual-port ESP32-S3 boards, use **COM** or **UART**. Back up anything you need first. Flashing replaces the bootloader, partition table and application.

From the extracted folder, provide the exact `--chip` value from the [board table](#compatible-esp32-boards) and your serial port. This example uses an ESP32-S3 on `COM3`.

```sh
uv run --with esptool==5.7.0 tools/flash.py --chip esp32s3 --port COM3
```

### Connect with a phone

1. Join **Lolisoft Radar-XXXX** from your phone. Stay connected if it warns about missing internet. If the captive portal does not open, visit [192.168.4.1](http://192.168.4.1/).
2. Choose your 2.4 GHz network, enter its password and tap **Connect ESP32**. Save the address shown on the success screen.
3. Rejoin your home Wi-Fi and open [radar.local](http://radar.local/) or the saved IP address.

**Use a trusted network.** The setup hotspot is open and sends the password over unencrypted HTTP. Use a private location. Boards with a USB-to-UART bridge on UART0 can also [set up Wi-Fi over USB](docs/GUIDE.md#change-networks-or-recover-access). Keep the dashboard and API on a trusted LAN. They have no login. Use the sensor only with occupants’ consent.

<p align="center">
  <img src="docs/wifi-setup.png" width="205" alt="Phone connected to the ESP32 setup hotspot with a sample 2.4 GHz network selected">
  <img src="docs/mobile-motion-dashboard.png" width="244" alt="Mobile dashboard displaying a motion alert and the Calibrate button">
</p>

## Dashboard appearance and help

Open **Appearance** at the top right or tap the sun or moon on a phone. Choose **System** to follow your device, or select **Light** or **Dark**. Set contrast independently to **Low**, **Standard** or **High**. Your browser remembers both choices when local storage is available.

The colored cards on **Overview** summarize the motion pattern, last movement, room baseline and sample quality. The green squares below **Signal activity** show the peak score in each time interval. Tap or hover over a square to see when the peak occurred. An empty outline means that interval has no samples.

The signal activity chart shows the average and peak of available samples for the selected time range. Hover over the chart or focus it and use the arrow keys to inspect samples. **Home** and **End** jump to the earliest and latest available points.

Select **Help** or press **?** to search the **Field guide**. Topics for the current page appear first. Try searching for **calibration** or **heatmap**, then choose **Open page** where available. For a quick tip, tap an **ⓘ** beside a label, hover over it or focus it with the keyboard. Help works offline on the ESP32 and in the demo.

![Searchable offline Field guide in the Lolisoft WiFi Radar dashboard for ESP32 Wi-Fi CSI sensing](docs/field-guide.png)

## Signal Lab

Open **Lab** in the v3 dashboard for ten Wi-Fi sensing experiments. They use the same ESP32 and router. After [calibration](#wi-fi-csi-heatmap-and-router-placement), walk through the signal path, wait for the room to settle, then open **Ghost Replay** and watch the 24 bands change in slow motion.

![Signal Lab dashboard with ten ESP32 Wi-Fi CSI experiments for replay, gesture control, room surveys and generative art](docs/signal-lab.png)

| What you can try | Tools |
| --- | --- |
| Compare two walks | **Ghost Replay** overlays recordings up to a minute long. **Motion DNA** compares the band patterns, duration, peak and rhythm of motion events. |
| Survey a room | **Room memory** compares quiet states such as a door open or closed. **Sensitivity map** scores a walk at each spot you choose. |
| Teach the ESP32 | **Gesture control** recognizes up to three short actions. **Environmental learning** can filter familiar disturbances from alerts while preserving the original motion log. |
| Explore the detection limit | **Micro-motion** plots repeating signal changes. **Stealth challenge** gives you 20 seconds to cross the link undetected. |
| Make signal art | **Wi-Fi Sculpture** turns recent CSI into five interactive 3D views. **Light painting** creates a downloadable 3840 × 2560 PNG. |

| Ghost Replay | Light painting |
| --- | --- |
| ![Ghost Replay activity trace with playback controls and an interactive 3D view of Wi-Fi frequency bands](docs/ghost-replay.png) | ![Wi-Fi Light painting preview generated from recorded band activity with style and palette controls](docs/light-painting.png) |

The ESP32 handles detection, trained actions and game timing. Your browser draws the charts and stores saved takes, prints and surveys locally. [Follow the Signal Lab guide](docs/GUIDE.md#signal-lab) for recording steps, calibration and limits.

## Wi-Fi CSI heatmap and router placement

Place the board and router on opposite sides of the area you want to monitor. Keep both fixed, leave the room still and press **Calibrate**. Allow at least 12 seconds. Once calibration finishes, walk across the link, then stop and watch the activity trace fall.

| One minute of Wi-Fi activity | Room layout |
| --- | --- |
| ![CSI heatmap showing short bursts of activity across 24 frequency bands over 60 seconds](docs/wifi-csi-heatmap.png) | ![Floor plan with the router and ESP32 placed on opposite sides of a room](docs/esp32-router-placement.png) |
| Each row is a frequency band. In light mode, darker cells show more activity. Tap a cell for its score and age. | Drag the icons to record your installation. The line shows the path you configured. |

The circular radar and heatmap visualize signal changes. A single Wi-Fi link cannot determine a person’s direction, distance or position. [Learn how the ESP32 processes CSI](docs/GUIDE.md#how-the-esp32-processes-wi-fi-csi).

## Train the sensor to compare walking and object movement

Basic motion detection works as soon as calibration finishes. To compare two familiar movements, open **Training** when sample quality is at least 60/100.

1. Choose **Record a walk**. Wait for the three-second countdown, walk across the link once and stand still for the rest of the eight-second recording.
2. Choose **Record an object**. Repeat one action, such as swinging a door, while keeping your body away from the signal path.
3. Save at least **three examples of each**. Try both actions again and check **Overview → Motion pattern**.

![Motion training dashboard recording a walk with four seconds left and three saved examples in each group](docs/motion-training.png)

A match measures similarity to your examples. The sensor cannot verify who or what moved. Weak or ambiguous events can stay unclassified. The ESP32 stores numerical summaries, with up to six per group. [See how training and retraining work](docs/GUIDE.md#teach-the-board-two-motion-patterns).

## Motion history and CSV export

**Event log** records the start, duration and peak of each motion episode. If the signal settles into a different pattern after motion stops, the board can also record a **Scene changed** event. For example, someone may walk through a door and leave it open.

![Event log showing total motion time, room changes, a walking match, event timestamps and the Export CSV button](docs/motion-event-log.png)

The board retains 24 recent transitions. The browser caches up to 500 observed events. Filter by event type and select **Export CSV** to save the results. [Event history details](docs/GUIDE.md#read-the-event-log)

## ESP32-S3 RGB LED and signal diagnostics

On compatible ESP32-S3 boards, the onboard RGB LED follows the six most active frequency bands. It shifts from blue through green to red as activity increases. Pulsing purple means calibration is underway. Pulsing amber means samples are missing.

![ESP32-S3 heatmap LED settings at 25 percent brightness on GPIO48 beside 24 live band indicators and sample diagnostics](docs/esp32-s3-rgb-led.png)

Open **Settings → Heatmap LED** and select **Test RGB**. The default is GPIO48. Some board revisions use GPIO38. Set brightness to zero to switch the light off. [LED pin and board revision guide](docs/GUIDE.md#use-the-esp32-s3-heatmap-led)

## Sensors and GPIO

Open [**Sensors**](http://radar.local/#sensors) on v3.4.0 to connect up to six modules alongside Wi-Fi motion sensing. A fresh board starts with no modules. Choose **Add module**, select a model, assign GPIO pins, set the sampling interval and select **Save module**. The ESP32 remembers these settings after a restart.

![Simulated room temperature history, sensor readings, digital output and GPIO assignments](docs/sensors.png)

| What to measure or control | Supported modules |
| --- | --- |
| Temperature, humidity or pressure | BME280, BMP280, SHT31, DHT11, DHT22, DS18B20 |
| Ambient light | BH1750 |
| Motion or switch state | PIR, digital input |
| Probe readings | Analog input, soil moisture probe |
| On/off signal | Digital output with optional active-low control |

Keep **Sensors** open to chart up to an hour of readings. Pause to inspect a time range or export CSV before closing the tab. See the [wiring and GPIO guide](docs/GUIDE.md#connect-sensors-and-configure-gpio) before connecting hardware. Live output controls are accessible to anyone on the LAN.

## ESP32 system monitor

Open **System** in the top navigation to see estimated CPU load per core, the busiest FreeRTOS tasks, free memory and chip temperature when available. Check the firmware version, flash layout, uptime and last reset cause when troubleshooting a board.

![ESP32 system monitor with CPU and memory charts, FreeRTOS task activity and board diagnostics](docs/system.png)

The browser requests a sample once a second while **System** is visible. **Pause** stops those requests while motion sensing continues. Choose **Download report** to save a local JSON snapshot with recent readings. [How to read the system monitor](docs/GUIDE.md#read-the-system-monitor)

## Smart home

Open [Smart Home.cmd](Smart%20Home.cmd) in the extracted smart home package. Choose Apple Home on a TTGO T-Display or ESP32-C3 Super Mini OLED, a Matter companion for Google Home or Tuya, or standalone firmware. See [installation and pairing](docs/SMART_HOME.md) for the build steps, controller requirements and limitations.

**Apple Home** runs directly on the board. Follow the live link on **Overview** or open **Settings → Apple Home** to check pairing and adjust the controls. Use the dashboard for graphs and numeric readings. The [built-in Home app ignores custom characteristics](https://github.com/HomeSpan/HomeSpan/blob/master/docs/FAQ.md). Compatible third-party HomeKit clients can read [eight additional metrics](docs/SMART_HOME.md#homekit-metrics).

- **Motion** reports movement and **Occupancy** stays active for the configured hold time. **Strong Motion** triggers when accepted motion reaches a score of 75 by default. Adjust it from 1–100. The trigger lasts two seconds after the last qualifying sample. **Room Change** shows **Open** when the Wi-Fi baseline changes and **Closed** when it returns to normal. It cannot tell whether a door is open.
- **Radar Alerts** starts on. Turn it off to pause HomeKit detections, gesture presses and activity counts. Local sensing and counters, MQTT and Matter continue. **Noise Filter** starts on and screens out trained disturbances. You can also calibrate the radar and assign actions to three [gesture buttons](docs/SMART_HOME.md#apple-home-controls).
- **Radar Display** controls the screen. On TTGO, **Show Activity**, **Show Heatmap** and **Show Stats** wake the display and select a page. **Auto Rotate** starts off and defaults to 10 seconds per page, adjustable from 5–120 seconds. Selecting a page stops rotation. With USB on the left and the screen awake, tap the lower button to advance manually.

Use the [local control API](docs/SMART_HOME.md#local-control-api) only on a trusted LAN. The dashboard uses plain HTTP without a login.

The experimental Matter companion reads the radar over the LAN and needs a computer that stays on. It uses the recent-motion hold time by default. A stationary person can go undetected.

## Home Assistant, MQTT and local API

- **Home Assistant** can discover nine entities over [MQTT](docs/MQTT.md), including raw motion, filtered motion and scene changes. A separate [gesture topic](docs/MQTT.md#trigger-a-light-with-a-gesture) can trigger a light. Configure your broker and rebuild to enable MQTT. It is off in the release images.
- **REST** clients can read the current state from `GET /api/status`, the last minute of signal history from `GET /api/history`, [connected modules](docs/API.md#sensors-and-gpio) from `GET /api/sensors` or [board diagnostics](docs/API.md#system-diagnostics) from `GET /api/system`.
- **WebSocket** clients can subscribe to `/ws` for about four updates per second. See the [API reference](docs/API.md) for payloads and controls.

## Frequently asked questions

### Can one ESP32 detect a stationary person?

A still person can go undetected. The presence timer holds a recent motion event for 30 seconds by default. It cannot confirm continued occupancy. This experimental project is unsuitable for safety or security decisions.

### Why does the dashboard show no CSI signal?

Check that the board is on 2.4 GHz and the gateway answers pings. Open **Settings → Signal diagnostics** to inspect sample rate and packet gaps. [Troubleshoot the readings](docs/GUIDE.md#read-the-dashboard).

### How do I change Wi-Fi networks?

Choose **Wi-Fi → Start setup hotspot**. If the previous router is unavailable, hold **BOOT** for four seconds while the ESP32 is running. Then [connect with a phone](#connect-with-a-phone).

## Rebuild from source

Use ESP-IDF 5.5 and a checkout path without spaces. The first build downloads Espressif mDNS 1.8.2. Replace `esp32s3` with the [target for your chip](#compatible-esp32-boards) and `COM3` with your port.

```sh
python tools/pack.py
cd firmware
idf.py set-target esp32s3
idf.py build
idf.py -p COM3 flash monitor
```

The [PlatformIO configuration](firmware/platformio.ini) provides optional environments for all five targets. This build path is unverified. Keep `firmware/src/secrets.h` and any binaries built with private credentials out of public releases.

[Setup and calibration guide](docs/GUIDE.md) · [Tests and release checklist](docs/RELEASING.md) · [MIT license](LICENSE) · [Third-party notices](docs/THIRD_PARTY.md)
