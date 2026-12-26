# Wi-Fi Radar setup and calibration guide

[Board compatibility](#board-compatibility) · [Install the firmware](../README.md#flash-the-esp32-firmware) · [Connect with a phone](../README.md#connect-with-a-phone) · [Field guide](#use-the-field-guide) · [Sensors](#connect-sensors-and-configure-gpio) · [System](#read-the-system-monitor) · [Signal Lab](#signal-lab) · [Local API](API.md)

## Board compatibility

Match the chip marking to the [firmware target](../README.md#compatible-esp32-boards). Each build needs at least **4 MiB of standard DIO flash** and a **2.4 GHz router that answers pings**. Hardware checks cover motion sensing on ESP32-S3 and TTGO T-Display V1.1, plus startup on the ESP32-C3 Super Mini OLED. Check sampling and calibration on your board before training.

| Chip | Installer option | BOOT pin | Onboard RGB control |
| --- | --- | --- | --- |
| ESP32 (dual-core) | `--chip esp32` | GPIO0 | No |
| ESP32-S2 | `--chip esp32s2` | GPIO0 | No |
| ESP32-S3 | `--chip esp32s3` | GPIO0 | WS2812 on GPIO48 or GPIO38 |
| ESP32-C3 | `--chip esp32c3` | GPIO9 | No |
| ESP32-C6 | `--chip esp32c6` | GPIO9 | No |

The classic ESP32 image expects two cores. Single-core variants such as ESP32-SOLO-1 need a custom build. The S2, C3 and C6 images are built for one core. The prebuilt images use DIO flash at 40 MHz for classic ESP32 and 80 MHz for the other four chips. Check the module specifications before flashing.

**ESP32-C6 is experimental.** The firmware limits the station to 802.11b/g/n on a 20 MHz channel. It processes only [802.11n HT20 training fields](https://github.com/espressif/esp-idf/blob/v5.5/components/esp_wifi/include/esp_wifi_he_types.h#L60-L66) and skips legacy and Wi-Fi 6 HE frames. Enable 802.11n on your 2.4 GHz router and check **Settings → Signal diagnostics** for a steady sample rate. A successful connection alone cannot confirm CSI capture. After calibration, walk across the link and check the activity trace.

The project follows [ESP-IDF 5.5’s stable targets](https://github.com/espressif/esp-idf/blob/v5.5/tools/idf_py_actions/constants.py#L32-L33) and its [Wi-Fi CSI capability check](https://github.com/espressif/esp-idf/blob/v5.5/components/esp_wifi/Kconfig#L144-L146). ESP32-C2, ESP32-H2 and ESP32-P4 lack the required CSI support in this SDK. ESP32-C5 and ESP32-C61 are preview targets in 5.5. This project also excludes ESP8266.

### TTGO T-Display V1.1

Use this profile for the [original LILYGO T-Display](https://github.com/Xinyuan-LilyGO/documentation/blob/master/en/products/t-display-series/t-display/index.md) with the classic ESP32 and 240×135 ST7789V panel. The T-Display S3 uses different hardware. From a checkout without spaces, run these commands in ESP-IDF 5.5. Replace `COM5` with the board’s USB serial port.

```sh
python tools/pack.py
cd firmware
idf.py -B build-ttgo -D IDF_TARGET=esp32 -D SDKCONFIG=sdkconfig.ttgo -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;ttgo.defaults" build
idf.py -B build-ttgo -p COM5 flash monitor
```

The separate configuration and build directory keep the default ESP32 profile available. Hold the board with USB on the left. Join the network on the setup screen and open **http://192.168.4.1/**. After joining your router, the footer shows the dashboard IP. Keep the room still until calibration finishes.

| Button | Action |
| --- | --- |
| Tap the lower button (GPIO35) | Cycle through live activity, the 24-band CSI heatmap and statistics. The footer marks the current page. |
| Tap the upper button (BOOT, GPIO0) | Return to the live page. When connected, restart calibration. |
| Hold BOOT for four seconds during operation | Reopen Wi-Fi setup. |

The live page shows **QUIET** in green, **MOTION** in red and **CHANGE** in amber. The number is activity from 0 to 100. A dashed line marks the threshold. On the heatmap, newer samples appear on the right. Dark gaps mean unavailable samples. Statistics show event counts, quality, sample rate and Wi-Fi channel.

The display, buttons and battery circuit use dedicated pins. For sensors, the profile offers digital GPIO21, 22, 25, 26, 27, 32 and 33, plus ADC1 inputs 32, 33, 36 and 39. Older assignments on unavailable pins stay disabled until you reassign them in **Sensors**.

### ESP32-C3 Super Mini OLED

Build the current source for `esp32c3`. The [0.42″ Super Mini](https://michiel.vanderwulp.be/domotica/Modules/ESP32-C3-SuperMini-OLED/) has a 72×40 display on **SDA GPIO5, SCL GPIO6**. The C3 firmware checks I²C address `0x3C` once at boot. An acknowledgement identifies the address only. If your board has other hardware on those pins, turn off `CONFIG_RADAR_C3_OLED` in `idf.py menuconfig` before building.

| Polish display text | Meaning |
| --- | --- |
| USTAW WIFI | Join the setup network shown across two lines, with a space between them. Open `192.168.4.1`. |
| WIFI… / BRAK WIFI | Connecting / setup attempt failed. Check the Wi-Fi details and try again. |
| KALIBRACJA | Keep the room still while calibration advances to 100%. |
| CISZA / RUCH / ZMIANA | Quiet / motion detected / lasting scene change. |
| BRAK CSI | The station has an IP address but lacks fresh signal samples. |

After connection, the bottom line shows the dashboard IP. **AKT** is the activity score from 0 to 100. The ticks on the bar mark the motion threshold. The bars and negative number show Wi-Fi strength in dBm.

If a line is clipped, check the panel offsets in [radar_oled.c](../firmware/src/radar_oled.c). The defaults are column 30 and COM offset 12, as in the [72×40 WiseChip layout](https://github.com/olikraus/u8g2/blob/master/csrc/u8x8_d_sh1106_72x40.c). For the [SSD1306 ER layout](https://github.com/olikraus/u8g2/blob/master/csrc/u8x8_d_ssd1306_72x40.c), use column 28 and COM offset 0 and rebuild.

The OLED uses no sensor slot. Under **Sensors → GPIO assignments**, select GPIO5 or GPIO6 to check for **OLED**. Use that same SDA/SCL pair for other I²C devices, each with a unique address. An enabled module already using either pin for a different purpose or I²C on another pair takes priority at boot. Disable or reconfigure that module and restart the board to retry detection. If no device responds, both pins remain available.

## Use the Field guide

The ESP32 dashboard and the standalone demo include searchable help. Search runs locally without internet access.

- **For a quick explanation**, tap an **ⓘ** beside a section label. You can also hover over it or use **Tab** to focus it. Follow the link in the tip for the full guide entry.
- **To change the theme**, select **Appearance** at the top right or tap the sun or moon on a phone. Choose System, Light or Dark, then Low, Standard or High contrast. Settings are saved in this browser.
- **To find a topic**, choose **Help** or press **?**. The **Field guide** prioritizes the current section. Search for a term such as **calibration** and choose **Open page** when the entry links to a dashboard page.
- **To dismiss help**, press **Escape** or use the guide’s close button.

## Change networks or recover access

- From the live dashboard, use **Wi-Fi → Start setup hotspot**. The dashboard shows its exact name and a button to stop it. A configured board closes the hotspot automatically after five minutes.
- If the previous router is unavailable, power up normally, wait a few seconds and hold **BOOT** for four seconds. The firmware reads GPIO9 on ESP32-C3 and ESP32-C6, or GPIO0 on the other three targets. Release the button and join the setup network. Holding BOOT during reset can enter the chip’s download mode.
- **Optional USB provisioning** uses UART0 at 115200 baud through a USB-to-UART bridge. On dual-port boards, use **COM** or **UART**. If your board has only native USB, use the [setup hotspot](../README.md#connect-with-a-phone) for credentials.
- For the Windows USB tool, install Python 3 with Tk and run `py -3 -m pip install pyserial`. Connect the USB-to-UART port and double-click **Set up Wi-Fi.cmd**. Select your port and click **Check status** for the current address. Saving a secured network over USB writes directly to flash and reboots the ESP32.
- A configured board automatically retries its saved network. Reflashing these release files preserves the NVS partition, including network details and tuning.

### Privacy and access

The setup network is open, limited to one client, and has no internet forwarding. HTTP carries the submitted password without encryption, so use it only in a private place or use USB. A new board without credentials keeps the setup network open until configured. Do not leave an unconfigured board unattended. Credentials reside in the board's ordinary NVS flash. The dashboard and API have no account login. Keep the ESP32 on a trusted LAN and do not forward its port to the internet. Use the sensor only where occupants agree to it.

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

The activity score runs from 0 to 100 and measures relative channel variation. A single Wi-Fi link cannot tell you where a person is.

- **Sample quality** turns red when the board reports unstable sampling. A gray card with a dash means readings are unavailable. Open the card to check signal diagnostics in Settings.
- **Motion radar** shows 24 frequency bands. In light mode, band 01 starts at the top and the numbers increase clockwise. Higher scores extend farther from the center. Blue circles mark up to three distinct peaks.
- **Signal activity** shows the last 1, 5 or 15 minutes. The squares under the line divide that range into 60 equal intervals, or 30 on smaller charts. Tap a green square for the interval’s peak score and time. Empty outlines mark intervals without samples.
- **Activity heatmap** shows the same bands over the past minute. The newest samples appear on the right. In light mode, the radar rim and heatmap share a scale from pale teal for quiet readings to deep blue for strong activity. Stripes indicate missing samples. In dark mode, warmer colors indicate stronger activity and dark gaps indicate missing samples.
- **Inspect a reading** by tapping or hovering over a radar sector or heatmap cell. With the chart focused, use the arrow keys to explore and Escape to clear. On the heatmap, up and down change the band and left and right move one second at a time.
- **Room layout** lets you drag the router and ESP32 symbols to record their placement in this browser.

The room name defaults to **Living room**. Select the pencil to rename it. Set sensitivity from 1 to 100 or change the recent-motion hold from 5 to 120 seconds in **Settings**. Defaults are 65 and 30 seconds. Raising sensitivity lowers the detection threshold. Try small adjustments after an empty-room calibration. Check for false alarms from doors, moving curtains or fans.

Use **Settings → Signal diagnostics** to inspect the bands, accepted samples and skipped frames. Some skips are normal because the detector limits how often it processes frames. If quality stays low, check that the gateway answers pings, improve the 2.4 GHz link and recalibrate in a quiet room. A strong Wi-Fi signal alone does not guarantee consistent samples.

## Connect sensors and configure GPIO

Open [Sensors](http://radar.local/#sensors) on the ESP32 or try the standalone demo first. The demo simulates all readings and switches. A fresh board has six empty slots. Wi-Fi motion sensing runs independently.

1. **Check the pinout.** In **Add module**, select the model to see the GPIO choices for your chip. Match GPIO numbers to the schematic of your exact board. Some boards use additional pins for displays, cameras or other peripherals.
2. **Disconnect power before wiring.** Connect a common ground, supply the module as specified by its manufacturer and use 3.3 V signals. Check any pull-ups on the module. Never connect 5 V directly to an ESP32 GPIO. See [Espressif’s GPIO limits](https://docs.espressif.com/projects/esp-faq/en/latest/hardware-related/hardware-design.html#what-is-the-voltage-tolerance-of-gpios-of-esp-chips).
3. **Power up and configure.** Return to **Sensors → Add module**. Choose the model, name the module, match the pins and set the sampling interval in seconds. For I²C devices, match the hardware address too. Choose **Save module** and wait for the first reading.
4. **Verify the signal.** For example, cover a BH1750 light sensor for several sample intervals. Its lux reading should fall. If readings fail, check the selected model, wiring, pull-ups and address. A successful save confirms the configuration only. A disconnected analog or digital pin can still return a value.

| Module | Connection and checks |
| --- | --- |
| BME280, BMP280, SHT31, BH1750 | Use the same SDA and SCL pair for every I²C device, with a different address for each. Check for [pull-up resistors](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32/api-reference/peripherals/i2c.html) on both lines. BME280 and BMP280 share the same two address choices. Only BME280 measures humidity. |
| DHT11, DHT22 | Give each sensor a separate data pin with a [pull-up to 3.3 V](https://learn.adafruit.com/dht/connecting-to-a-dhtxx-sensor). Allow at least two seconds between samples. |
| DS18B20 | Use one probe per pin. Connect VDD to 3.3 V and fit a [4.7 kΩ pull-up](https://support.analog.com/en-US/knowledgebase/article/000094969) from DQ to 3.3 V. This driver needs external power. |
| PIR, digital input | Connect the signal line to one GPIO. For a switch, use an external pull-up to 3.3 V, wire the switch to ground and select active low. Brief pulses between samples can be missed. |
| Analog input, soil moisture | Use the analog output of the probe and an offered ADC1 pin. Readings are raw counts from 0 to 4095. Record a dry and a wet sample with your probe to see how the values change. |
| Digital output | Use a harmless test circuit designed for a 3.3 V logic signal. Active low drives the pin low for on and high for off. Saving that output or restarting firmware resets it to off. The switch reports the commanded state, with no feedback from the load. |

**Keep output controls on a trusted LAN.** Anyone with access to the board can change pins and toggle outputs. Choose circuits that tolerate changes during startup or loss of power. Do not rely on these controls for safety.

Select a pin under **GPIO assignments** to check its use. Choose **Use GPIO** on a free pin to start setup there. To change a module, select it under **Modules** and choose **Edit**. Uncheck **Enabled** and save to release the pins while keeping the settings in flash. Disconnect unused hardware before assigning that pin elsewhere. **Remove** frees the slot.

### Chart and export readings

Select a module and then a measurement, such as temperature or humidity. Choose **1m**, **5m**, **15m** or **1h** to change the chart window. For temperature, switch between °C and °F. Use **Pause** to hold the view. Tap or point at the trace to inspect a reading, or focus the chart and use the left and right arrow keys. Choose **Resume** to collect fresh data.

Keep **Sensors** visible to collect up to 60 minutes of readings in this tab. The board keeps sampling while the page is hidden or paused. The [sensor API](API.md#sensors-and-gpio) provides the latest reading only.

- **Export CSV** saves all measurements for the selected module in the chosen time window. Temperatures in the file use °C. Export before reloading the page.
- **Clear history** clears the selected module’s samples across all time windows in this tab. Other modules and board settings stay intact.

## Read the system monitor

Open **System** in the top navigation or visit [radar.local/#system](http://radar.local/#system). The browser requests [board diagnostics](API.md#system-diagnostics) once a second while the page is visible and plots recent readings. Use **Pause** to inspect a point and **Resume** to collect fresh samples. Switching pages or hiding the tab also stops these requests. The ESP32 continues sensing motion.

| Reading | How to interpret it |
| --- | --- |
| CPU and tasks | Each core shows the estimated percentage of time spent outside its FreeRTOS idle task. The dashboard averages the core loads. A task using 100% occupies one core. The list shows up to six busy tasks and excludes idle tasks. |
| Temperature | When available, the sensor reads the chip die in °C. Workload can warm the chip above room temperature. |
| Internal heap | Compare free memory with the total available for byte allocations. The minimum shows the low point since boot. The largest free block shows how much can fit in a single allocation. |
| PSRAM | External RAM appears separately when enabled. The physical board may contain PSRAM even when the firmware leaves it disabled. |
| Flash | The firmware uses a 4 MiB layout, so a board with more flash can show a larger physical capacity. Compare the running app with its partition to see how much room that image has. |
| NVS | When available, used and total entries describe space for saved settings and training data. |
| Board and boot | Check the chip, revision, core count, CPU clock, firmware and ESP-IDF versions. A short uptime and the last reset cause can help explain a gap in monitoring. |

After the first request or a gap longer than six seconds, allow a second sample for CPU estimates. They use the actual interval between readings and can stay unavailable if runtime statistics are disabled. **Download report** saves a JSON snapshot and recent numeric history from this browser. The report excludes Wi-Fi and broker credentials.

If a custom build always shows dashes for CPU usage, check the active ESP-IDF configuration. Older `sdkconfig` files can override the project defaults. In `idf.py menuconfig`, enable FreeRTOS runtime statistics and choose the ESP timer as their clock. Rebuild and flash the firmware. The distributed builds enable these settings.

## Teach the board two motion patterns

1. Calibrate with the area empty. Wait for stable sample quality of at least 60. Leave your phone still and open **Training**.
2. Select **Record a walk**. After the three-second countdown, walk across the link once at a normal pace. Stop and stay still for the remainder of the eight-second recording.
3. Select **Record an object** and repeat one distinct action such as swinging a door. Keep your body out of the link as much as possible and let the object settle. A person moving a chair may dominate the signal.
4. Collect **at least three accepted examples of each**. Retry weak recordings with a clearer, longer movement. For a poor signal, fix the link first. **Cancel recording** discards the current attempt.
5. Try a fresh walk and a fresh object movement without recording. Check **Overview → Motion pattern** and the **Event log**. Also try an unrelated movement. Compare repeated results before using a match in an automation.

The board stores up to six numerical summaries per group in flash. Each additional example replaces the oldest in that group. The summaries describe timing, strength and how activity spreads across bands. Raw CSI recordings are not saved. A live match can change when the motion ends, then remains visible for up to three seconds. Similarity describes how closely the motion resembles your examples. A score of 90 does not mean a 90% chance that a person moved.

Examples survive a restart and recalibration. Changing access point or channel suspends matching and recording until you return to the original link or choose **Clear examples**. A mesh network can change access points even if the network name stays the same. If you move either device or permanently rearrange the room, clear the examples, recalibrate and retrain.

## Read the event log

**Event log** shows motion episodes, total time in motion, scene changes and uptime since boot. A scene can remain changed through multiple walks. Each episode has a peak and duration, and motion can carry a pattern match. Packet gaps or recalibration can interrupt an episode without recording a false stop. The log also records calibration, signal loss and recovery.

The board holds the latest **24 transitions** and about a minute of signal samples in RAM. The browser caches up to 500 observed events per origin and estimates event times using the device uptime and browser clock. Keep the tab open to capture more than the board's buffer. Use **Event log → Export CSV** to save the filtered history with UTC times, peaks, durations, pattern labels, interruptions and data source. Signal charts cover the last 1, 5 or 15 minutes. Longer traces fill while the page is open.

The CSV field `pattern_match` uses `human` for a walking match, `object` for a trained object movement and `unknown` when no match is available. These are the same [labels used over MQTT](MQTT.md#interpret-the-readings).

## Use the ESP32-S3 heatmap LED

Only the ESP32-S3 build drives a compatible WS2812-style RGB LED. In **Settings → Heatmap LED**, choose the pin and brightness, then select **Save LED**. These settings survive a restart. The default is **GPIO48 at 25%**. Espressif documents GPIO48 on the original DevKitC-1 and GPIO38 on v1.1 in its [ESP32-S3-DevKitC-1 revision guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html). Check the schematic for your board revision. Other targets display the heatmap in the dashboard.

- **Test RGB** cycles red, green and blue for 1.5 seconds each. Verify the colors on the board. The dashboard can report a successful transmission even if the pin is wrong. If the LED stays dark, check the board revision and save the correct pin before retesting.
- **Blue → teal → green → amber → red** shows the smoothed average of the six most active bands, from quiet to strong. This can differ from the overall motion score.
- **Pulsing purple** indicates calibration. **Dim pulsing amber** means the board is waiting for data.
- A gesture match briefly lights the LED. During a **Stealth challenge**, the LED follows the game. Afterwards it returns to the live heatmap.
- Set brightness to **0%** to turn the LED off. An explicit test still runs at 25% when off, or at least 20% when enabled.

## Signal Lab

Open **Lab** in the v3 dashboard. Choose a tile, then use the tool selector or **All tools** to switch. The standalone HTML demo uses simulated data. For measurements, open the dashboard served by your ESP32. All ten tools use the existing 2.4 GHz link.

- [Ghost Replay](#ghost-replay) · [Motion DNA](#motion-dna) · [Wi-Fi Sculpture](#wi-fi-sculpture) · [Light painting](#light-painting)
- [Gesture control](#gesture-control) · [Environmental learning](#environmental-learning) · [Stealth challenge](#stealth-challenge)
- [Room memory](#room-memory) · [Sensitivity map](#sensitivity-map) · [Micro-motion](#micro-motion)

**Before recording**, fix the router and board in place. Press **Calibrate**, keep the room still for at least 12 seconds and wait for stable quality of 60/100 or better. Check **Settings → Signal diagnostics** if a control stays disabled. Use at least 10 samples per second for gesture and environmental training. Room measurements require at least eight.

| Where the data lives | What stays there |
| --- | --- |
| ESP32 flash | Network settings, tuning, walking and object examples, gesture and disturbance summaries. The board can recognize trained patterns with the dashboard closed. |
| ESP32 memory | Recent signal history, events, current game and live readings. A reboot clears this history. |
| Browser storage | Up to six saved takes, 24 motion prints, eight room profiles, a survey and personal bests per link. The demo has separate storage. |
| Browser tab | Live spectrum analysis and the current painting. Download a PNG to keep the image. |

Use the same browser and dashboard address to find saved work. A hostname and an IP address have separate storage. The Lab groups records by board, access point and channel. A mesh handoff or channel change can switch groups. Clearing site data removes local records. If storage is unavailable, changes may last only in the open tab.

### Ghost Replay

1. Walk through the link and let the signal settle. Open **Ghost Replay** to freeze the available history, up to 60 seconds. To refresh it, choose 10, 30 or 60 seconds and press **Capture latest**.
2. Select **Replay** at 0.25×, 0.5×, 1× or 2× speed. Drag the slider or tap the trace to inspect a moment. Gaps indicate missing samples.
3. Choose **Save take**, repeat the walk and capture it. Use **Overlay** for the saved take. The mint and violet traces start together. The 3D view follows mint. **Open** and **Delete take** manage saved recordings.

Replay uses time-stamped activity and band scores. It has no images or audio and leaves live sensing and the physical LED running.

### Motion DNA

Choose a completed motion under **Recorded event**. The 24 spokes show mean activity by band. Name the event and choose **Save print**. Compare a new event against a saved print under **My library**. Violet shows the saved print. **Remove** deletes that print.

The similarity score combines band shape, peak, duration and pulse count. It measures resemblance on a 0–100 scale. It cannot identify a person. Interrupted events and older records without band summaries are excluded. Saving a print leaves the board’s training examples unchanged.

### Wi-Fi Sculpture

Explore up to a minute of live activity as **Neon ocean**, **Holographic wireframe**, **Plasma cloud**, **Frequency waterfall** or **Cyberpunk radar**. Drag or use the arrow keys to rotate. Pinch or use **Zoom** to move closer. Toggle **Orbit**, **Freeze** the display to inspect a peak or **Reset** the view. A Canvas renderer takes over if WebGL is unavailable. Angles represent bands and the plots show signal change over time. They provide no location or direction.

### Light painting

Choose **Use recent** for the last minute of available data, or **Record 20s** and move through the link. Keep this page open or choose **Finish** early. The preview needs at least three valid snapshots. Try **Orbit bloom**, **Silk current** or **Afterglow** with any of four color palettes. Choose **Download PNG** to render a 3840 × 2560 image locally before replacing the capture or refreshing the page.

### Gesture control

1. Choose one of three slots. Give it a unique name of 1–20 characters using A–Z, a–z, digits, spaces, underscores or hyphens. Keep the phone still.
2. Press **Record**. Wait three seconds, then perform one action during the eight-second recording. Try two hand waves with a short pause near the ESP32 antenna. Keep the gesture under three seconds and let the signal settle.
3. Record three accepted examples at the same distance and pace. Test the gesture outside a recording. The detector looks for agreement with at least two examples and can leave an ambiguous movement unclassified.

A match flashes a compatible RGB LED. For local hands-free control, open **Wi-Fi Sculpture** and check **Control with trained gestures**. Slot 1 cycles styles, slot 2 toggles orbit and slot 3 freezes or resumes the live view. Replay ignores gestures. An [optional MQTT message](MQTT.md#trigger-a-light-with-a-gesture) carries the gesture slot number. Recognition works without a broker. Use reversible actions because other movements can match.

### Environmental learning

Train up to three recurring disturbances such as a moving curtain or an oscillating fan. Use the same **Record** sequence as gesture control. Run one disturbance alone during each capture. For a sustained source, let it run for at least four seconds. Only motion crossing the detection threshold is useful for filtering.

After three accepted examples in a slot, compare **Filtered motion** (`alert` over MQTT) with raw **Motion** (`motion`). Filtering can delay an alert by up to four seconds. A close match can mute the alert. Unclear matches pass through. The raw motion log and recent-motion timer continue normally. Test a real walk while the disturbance runs. If useful movement gets suppressed, clear that slot.

**Managing both libraries.** Each slot keeps the latest three accepted examples on the board. **Record again** replaces the oldest. Use **Clear** to change a slot’s name or action. If the access point or channel changes, return to the original link or choose **Clear both libraries** to retrain here. This removes gestures and disturbances while keeping walking and object examples. Finish training or a game before starting another recording.

### Room memory

Under **Room state**, enter a name such as “Door closed” and press **Save profile**. Stay out of the signal path for four quiet seconds. Movement restarts the sample. Open the door, let the room settle and save “Door open”. Choose a profile to overlay it or choose it again to follow the nearest match.

This tool compares the quiet shape of 24 normalized bands. A smaller offset means a closer match. **Similar profiles** means two states are too close to separate. **Unfamiliar pattern** means the closest profile exceeds its limit. Repeat both states to see if the distinction holds. Moving furniture or either device may require fresh profiles.

### Sensitivity map

1. Set the room name and grid dimensions before measuring. The default is four columns by three rows. Assign each cell a real spot, such as a doorway or a corner.
2. Select the cell and press **Measure cell**. Get into place during the three-second countdown. Stay still for the two-second baseline, then step in place for four seconds. Keep the page visible.
3. Choose **Next cell**. Face the same way and repeat the same steps. Compare the 0–100 response above the quiet baseline and whether motion triggered. Retest weak cells.

The map uses the spots you enter manually. A single link cannot locate movement. Keep sensitivity fixed within a survey. Use **Reset survey** to change the grid or begin again after moving the board and recalibrating.

### Micro-motion

Keep the room still and this page visible. Choose a **Window** of 15, 30 or 60 seconds. The spectrum appears after six continuous seconds. A steady peak needs at least 12 seconds, three cycles and a consistent result across both halves of the recording. Use **Start over** after larger movement.

The trace compares small fluctuations in the two halves of the Wi-Fi spectrum. The shaded band spans 0.10–0.50 Hz. Fans, interference and other movement can create peaks there. This experiment cannot verify breathing, health or occupancy.

### Stealth challenge

Place the phone near the finish, choose **Easy**, **Standard** or **Expert** and press **Start round**. After a five-second countdown, cross the Wi-Fi path in **20 seconds**. The dial and compatible RGB LED turn yellow near the limit. Sustained activity above it turns red and ends the round with zero points.

Lower total activity and a lower peak earn up to 1,000 points. The browser keeps a personal best for each difficulty. You judge whether you crossed the room. One ESP32 runs one shared round. Use **Stop round** to end it early. A signal interruption ends the attempt.

## How the ESP32 processes Wi-Fi CSI

The ESP32 requests ping replies from its gateway about 20 times per second and filters radio frames for the associated access point. On a 20 MHz channel, the ESP32, ESP32-S2, ESP32-S3 and ESP32-C3 builds use the legacy long training field (L-LTF). The experimental ESP32-C6 build uses the high-throughput long training field (HT-LTF) from HT20 frames only.

The detector computes normalized amplitudes from 48 usable carriers. Neighboring pairs form 24 bands. The algorithm discards DC, edge carriers and potentially invalid first bytes. It uses a median filter, compensates for shared gain changes and excludes the two largest band deviations when comparing fast and slow averages against the calibrated noise floor.

Motion requires at least three active bands and three samples above threshold spanning at least 120 ms. It releases after 700 ms of lower activity. A separate comparison with the calibrated baseline measures lasting changes. A gap over 300 ms resets the motion filters. A gap over 1.2 seconds or a rate below 4 Hz triggers fresh calibration on recovery. Do not rely on this experimental sensor for safety or security decisions.

The design follows Espressif's [single-board router CSI example](https://github.com/espressif/esp-csi#41-get-router-csi) and [Wi-Fi CSI data layout](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-guides/wifi.html#wi-fi-channel-state-information). The detector and dashboard are implemented in this project.
