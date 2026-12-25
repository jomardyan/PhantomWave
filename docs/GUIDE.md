# Wi-Fi Radar setup and calibration guide

[Install the firmware](../README.md#flash-the-esp32-firmware) · [Connect with a phone](../README.md#connect-with-a-phone) · [Local API](API.md)

## Change networks or recover access

- From the live dashboard, use **Wi-Fi → Start setup hotspot**. The dashboard shows its exact name and a button to stop it. A configured board closes the hotspot automatically after five minutes.
- If the previous router is unavailable, power up normally, wait a few seconds and hold **BOOT** (GPIO0) for four seconds. Release it and join the setup network. Holding BOOT during reset can enter the chip's download mode instead.
- To provision over USB on Windows, install Python 3 with Tk and run `py -3 -m pip install pyserial`. Connect the USB-to-UART port and double-click **Set up Wi-Fi.cmd**. Select your port and click **Check status** for the current address. Saving a secured network over USB writes directly to flash and reboots the ESP32.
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

The activity score runs from 0 to 100. It measures relative channel variation and has no distance or probability units. The sweeping radar displays the activity of **24 frequency bands**. Its dots and angles do not show where anyone is. The heatmap shows the same bands over the last minute, with older readings on the left. Press or hover over a cell to inspect the band, score and age. Dark gaps mean readings were unavailable. Drag the router and ESP32 symbols on the room diagram to record their placement in this browser.

The room name defaults to **Living room**. Select the pencil to rename it. Set sensitivity from 1 to 100 or change the recent-motion hold from 5 to 120 seconds in **Settings**. Defaults are 65 and 30 seconds. Raising sensitivity lowers the detection threshold. Try small adjustments after an empty-room calibration. Check for false alarms from doors, moving curtains or fans.

Use **Settings → Signal diagnostics** to inspect the bands, accepted samples and skipped frames. Some skips are normal because the detector limits how often it processes frames. If quality stays low, check that the gateway answers pings, improve the 2.4 GHz link and recalibrate in a quiet room. A strong Wi-Fi signal alone does not guarantee consistent samples.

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

## Use the ESP32-S3 heatmap LED

In **Settings → Heatmap LED**, choose the onboard RGB LED pin and brightness, then select **Save LED**. These settings survive a restart. The default is **GPIO48 at 25%**. Espressif documents GPIO48 on the original DevKitC-1 and GPIO38 on v1.1 in its [ESP32-S3-DevKitC-1 revision guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html). Other boards can differ. Check the board schematic for a compatible WS2812-style LED. The classic ESP32 build disables this feature.

- **Test RGB** cycles red, green and blue for 1.5 seconds each. Verify the colors on the board. The dashboard can report a successful transmission even if the pin is wrong. If the LED stays dark, check the board revision and save the correct pin before retesting.
- **Blue → teal → green → amber → red** shows the smoothed average of the six most active bands, from quiet to strong. This can differ from the overall motion score.
- **Pulsing purple** indicates calibration. **Dim pulsing amber** means the board is waiting for data.
- Set brightness to **0%** to turn the LED off. An explicit test still runs at 25% when off, or at least 20% when enabled.

## How the ESP32 processes Wi-Fi CSI

The ESP32 requests ping replies from its gateway about 20 times per second. It filters radio frames for the associated access point, queues the HT20 legacy training field, and computes normalized amplitudes from 48 usable carriers. Neighboring pairs form 24 bands. The algorithm discards DC, edge carriers and potentially invalid first bytes. It uses a median filter, compensates for shared gain changes and excludes the two largest band deviations when comparing fast and slow averages against the calibrated noise floor.

Motion requires at least three active bands and three samples above threshold spanning at least 120 ms. It releases after 700 ms of lower activity. A separate comparison with the calibrated baseline measures lasting changes. A gap over 300 ms resets the motion filters. A gap over 1.2 seconds or a rate below 4 Hz triggers fresh calibration on recovery. Do not rely on this experimental sensor for safety or security decisions.

The design follows Espressif's [single-board router CSI example](https://github.com/espressif/esp-csi#41-get-router-csi) and [Wi-Fi CSI data layout](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-guides/wifi.html#wi-fi-channel-state-information). The detector and dashboard are implemented in this project.
