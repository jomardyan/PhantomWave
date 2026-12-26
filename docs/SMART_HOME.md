# WiFi Radar in your smart home

The TTGO T-Display V1.1 and ESP32-C3 Super Mini OLED can run Apple Home directly. For Google Home or Tuya, a computer on your LAN can also publish the same radar as a Matter occupancy sensor. All modes keep the local dashboard.

## Choose a mode

Extract **WiFi-Radar-Smart-Home.zip** and run **Smart Home.cmd** on Windows. The launcher uses [uv](https://docs.astral.sh/uv/getting-started/installation/). On other systems, run `uv run --with esptool==5.7.0 python -B tools/smart_home.py` from the extracted directory.

| Choice | How it connects | What stays on |
| --- | --- | --- |
| 1 · Apple Home | DIY HomeKit motion, occupancy and room change sensors, switches and gesture buttons over Wi-Fi | ESP32 |
| 2 · Google Home | Matter occupancy sensor for a compatible development setup | ESP32, computer and Google Matter hub |
| 3 · Tuya / Smart Life | Experimental Matter occupancy sensor | ESP32, computer and a compatible Tuya hub for automations |
| 4 · Standalone | Radar dashboard on the local network | ESP32 |

Choices 1 and 4 replace the firmware, bootloader and partition table. Back up any existing data. Choose the exact board and its USB port, then type **FLASH**. Both builds use the same Wi-Fi settings partition. Apple Home uses an additional 64 KiB starting at `0x310000`. The package contains no Wi-Fi credentials or pairing codes. Choosing 2 or 3 leaves the board running its current firmware.

## Pair with Apple Home

1. Connect the radar to your 2.4 GHz home network. On first setup, join the hotspot shown on the board, open **http://192.168.4.1/** and select your router. Rejoin the home network on the iPhone. Check that the dashboard opens at the address on the board.
2. On the **TTGO**, hold the lower front button for **two seconds** with USB on the left. On the **C3 OLED**, tap **BOOT** briefly. The upper TTGO button starts calibration. Holding BOOT for four seconds opens Wi-Fi setup.
3. In the [Apple Home app](https://support.apple.com/en-us/104998) tap **+ → Add Accessory → More Options**. Select **WiFi Radar** with the same four-character suffix as the setup network. This DIY build uses the [open-source Espressif HomeKit SDK](https://github.com/espressif/esp-homekit-sdk). If Apple shows **Uncertified Accessory**, check the name and select **Add Anyway** for your radar.
4. The radar shows the code as **XXXX-XXXX**. Enter all eight digits in order, including any leading zeros, and assign the radar to a room. The screen hides the code after one minute. Repeat the button action to see it again and renew discovery. The board generates a fresh PIN at boot and saves paired controllers separately. Keep the PIN private.
5. After calibration, walk between the board and router. Check the motion sensor in Home. For example, use it to switch on a hallway lamp. [Apple Home automations](https://support.apple.com/en-us/102313) require a home hub.

**If the device is missing**, open More Options even if the scanner shows nothing. Wake discovery again using the button. The iPhone and radar need to reach each other over the LAN. Guest networks, client isolation and blocked multicast can prevent discovery. A paired accessory will no longer appear as available for setup.

**To move to a new home**, remove the accessory in Apple Home first. If you have lost access to the original home, connect the paired board to Wi-Fi and use a USB serial terminal at 115200 baud. Send `RADAR_HOME_RESET CONFIRM` followed by a newline. This removes all HomeKit controllers and reboots the board. It keeps radar and Wi-Fi settings. Switching to standalone firmware alone leaves saved pairings in flash.

## Apple Home controls

Follow the live Apple Home link on **Overview** or open **Settings → Apple Home** on the radar’s dashboard. You can check pairing, see which sensors are active and adjust controls there. Use the dashboard to set the Strong Motion threshold and the TTGO rotation interval.

| Apple Home item | How it works |
| --- | --- |
| **Motion** | Reports current movement. The noise filter can delay a trigger while it checks the pattern. |
| **Occupancy** | Each accepted detection restarts the timer. Set **Settings → Detection → Presence hold** on the dashboard to keep occupancy active for 5–120 seconds after movement stops. A person sitting still may go undetected. |
| **Strong Motion** | Triggers when the radar accepts motion and its activity score reaches the threshold, initially **75**. Choose an integer from **1–100**. The sensor stays active for two seconds after the last qualifying sample. |
| **Room Change** | A contact sensor that compares the Wi-Fi signal with the calibrated room baseline. **Open** means the baseline has changed. **Closed** means the signal is back to normal. This sensor cannot determine the position of a door or window. |
| **Radar Alerts** | On by default. Turn it off to clear all four HomeKit detections and pause gesture presses. HomeKit activity and event counts drop to zero. Local sensing and counters, MQTT and Matter continue. |
| **Noise Filter** | On by default. Teach recurring disturbances in **Lab → Environmental learning** to exclude them from Motion, Occupancy and Strong Motion. Turn it off to use raw detections. |
| **Radar Display** | Turns the board’s screen on or off. Tap a button to wake it. Wi-Fi setup, pairing and identification can temporarily light the screen. |
| **Calibrate Radar** | Tap once and keep the room still. This momentary switch resets itself. If the radar is busy, it rejects the request. Wait for the current task to finish and try again. |
| **Buttons 1–3** | Teach up to three gestures in **Lab → Gesture control**. Each recognized gesture sends one **Single Press** on the matching button. Assign an action to each press in Home. |
| **Show Activity**, **Show Heatmap**, **Show Stats** | TTGO only. Each momentary switch wakes the screen, selects its page and stops automatic rotation. The switch then turns itself off. |
| **Auto Rotate** | TTGO only. Off by default. Turn it on to wake the display and cycle through the three pages. The default is **10 seconds** per page, adjustable from **5–120 seconds**. |

With the **TTGO** screen awake and USB on the left, tap the lower button to stop rotation and advance one page. If the screen is off, the first tap wakes it. Hold the same button for two seconds to see pairing status. The board saves switch preferences, the selected manual page, threshold and interval across restarts.

The switches advertise separate [configured names](https://github.com/HomeSpan/HomeSpan/discussions/485). If Home keeps old labels after an update, close and reopen the app. Check the live switch indicators on the dashboard to identify each control. To rename one, touch and hold its tile, choose **Accessory Settings** and [edit its name](https://support.apple.com/guide/iphone/control-accessories-iph0a717a8fd/ios).

## HomeKit metrics

The built-in Apple Home app [ignores custom characteristics](https://github.com/HomeSpan/HomeSpan/blob/master/docs/FAQ.md), so it cannot show the radar’s custom numbers or graphs. Open the dashboard to see both. Third-party HomeKit clients that understand custom characteristics can read eight additional values on the primary **Motion** service.

<details>
<summary>Read-only HomeKit characteristics, UUIDs and local status fields</summary>

Each characteristic supports paired reads and change notifications (`pr`, `ev`). The radar refreshes these values every three seconds and updates them immediately when signal validity or reporting changes. The local fields below are relative to the root of `GET /api/status`.

| Characteristic | Format and unit | Local field | UUID |
| --- | --- | --- | --- |
| Motion Activity | `uint8`, 0–100% | `activity` | `76250DD4-9980-40AF-9674-DBF0785C108B` |
| Sample Quality | `uint8`, 0–100% | `quality` | `FA4767F2-3CD7-4E8C-AC5C-1BC8F9BBC7FF` |
| Wi-Fi RSSI | `int`, dBm | `rssi` | `67A504DC-6873-4EA7-959E-AD66972221B5` |
| Sample Rate | `uint16`, Hz | `pps` | `47E1A481-25B4-48F1-9D2B-47AEE74A8FA8` |
| Wi-Fi Channel | `uint8`, channel number | `channel` | `05BC7FA7-8A3A-404B-8E7B-27A49707392E` |
| Motion Count | `uint32`, events | `stats.motions` | `A9BA0380-41A9-494B-9968-51A8E52D2B13` |
| Room Change Count | `uint32`, events | `stats.changes` | `C48E0407-0DED-4ADE-B1FA-62758ABD4EA3` |
| Occupancy Hold | `uint8`, seconds | `hold` | `CEEAAB4B-8591-409A-B793-C254E71FAD26` |

When **Radar Alerts** is off, Motion Activity and both counts report zero. When reporting resumes the counts show the board’s current totals, including events during the pause. While the signal is invalid, every metric except Occupancy Hold reports zero. Check sensor validity before interpreting a zero.

</details>

## Local control API

Use the dashboard and HTTP API **only on a trusted LAN**. They use plain HTTP without a login. Anyone who can reach the board can change settings independently of HomeKit pairing. Keep the device off the public internet.

On Apple Home firmware, `GET /api/status` and the read-only `/ws` stream include a `homekit` object. This TTGO example shows occupancy still active after motion has stopped.

```json
{
  "homekit": {
    "paired": true, "ready": true, "display": true, "filter": true,
    "motion": false, "occupied": true, "valid": true, "alerts": true,
    "strong": false, "changed": false, "rotate": false, "calibrating": false,
    "page": 0, "rotateSeconds": 10, "strongThreshold": 75,
    "accessory": "WiFi Radar A1B2"
  }
}
```

`ready` means HomeKit is running. `paired` indicates a paired controller. `valid` means the sensor has fresh, calibrated samples. Check `alerts` as well before using the detection flags. `page` is **−1** on the C3. `accessory` contains the generated device name or an empty string. Pairing codes and custom Home labels stay off the HTTP API.

Send **one** setting per `POST /api/homekit` as a flat JSON object smaller than 128 bytes with `Content-Type: application/json`. Use the board’s LAN address or `http://radar.local/` on port 80. Browser requests must come from the same origin. The setup hotspot does not accept these commands.

| Example request body | Accepted values and effect |
| --- | --- |
| `{"display":true}` | Boolean. Turns Radar Display on or off. |
| `{"filter":true}` | Boolean. Controls Noise Filter. |
| `{"alerts":false}` | Boolean. Controls Radar Alerts. |
| `{"calibrate":true}` | Only `true`. Starts calibration if the radar is available. |
| `{"strongThreshold":75}` | Integer 1–100. Sets the Strong Motion threshold. |
| `{"page":1}` | TTGO only. Integer 0 for Activity, 1 for Heatmap or 2 for Stats. Wakes the display and stops rotation. |
| `{"rotate":true}` | TTGO only. Boolean. Turns Auto Rotate on or off. |
| `{"rotateSeconds":10}` | TTGO only. Integer 5–120. Sets seconds per page. |

Success returns `200` with `{"ok":true}`. An invalid command or body returns `400`. A disallowed host, origin or hotspot request returns `403`. If HomeKit is still starting, the board cannot start calibration or a command needs an unsupported display, the action returns `409` with `{"ok":false,"error":"Action unavailable"}`.

## Google Home and Tuya

Install [Node.js](https://nodejs.org/) 22.13 or newer with npm. Select 2 or 3 and enter the radar’s local IPv4 address. The launcher installs the locked dependencies and starts the same local Matter adapter for both apps. Keep the terminal open. Scan its QR code or type its manual code in your app. Keep the computer awake with IPv6 and multicast available. The [adapter guide](../tools/matter/README.md) explains how to restart, run multiple sensors and choose raw motion.

- **Google Home** requires a [compatible hub and test account](https://developers.home.google.com/matter/get-started). [Create a Matter integration](https://developers.home.google.com/matter/integration/create) for test VID `0xFFF1` and PID `0x8000`. Use a project member or field-trial account to commission the sensor.
- **Tuya / Smart Life** supports the [Matter occupancy sensor type](https://developer.tuya.com/en/docs/iot/Matter_Product_Feature_List?id=Kd5al450rf4nn). Your app or hub may reject a DIY device. Use a [Tuya-compatible Matter hub](https://developer.tuya.com/en/docs/iot/interoperability?id=Kd5alaz2qujgj) for automations and remote access. The adapter does not register a Tuya cloud product.

Apple Home and the Matter adapter can run together. The adapter uses the radar’s recent-motion hold by default. HomeKit’s **Noise Filter** and **Radar Alerts** switches leave Matter unchanged. During calibration and sample loss, the Apple sensors report a fault and the adapter marks the endpoint unreachable. Some apps may show no motion. A stationary person may go undetected. Use the radar for conveniences such as lights.

## Build the installer from source

Use ESP-IDF 5.5 and paths without spaces. Keep `firmware/src/secrets.h` out of the build. These commands use PowerShell in a fresh ESP-IDF shell and a separate build directory with its own sdkconfig for each profile.

```powershell
python tools/pack.py
git clone https://github.com/espressif/esp-homekit-sdk.git ../radar-homekit-sdk
git -C ../radar-homekit-sdk checkout 7aba0cf7804daf427142bc9be2f8285dc8f6491a
$sdk = (Resolve-Path ../radar-homekit-sdk).Path
Set-Location firmware
$env:RADAR_HOMEKIT_PATH = $null
idf.py -B build-ttgo -D IDF_TARGET=esp32 -D SDKCONFIG=sdkconfig.ttgo -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;ttgo.defaults" build
idf.py -B build-c3 -D IDF_TARGET=esp32c3 -D SDKCONFIG=sdkconfig.c3 -D SDKCONFIG_DEFAULTS=sdkconfig.defaults build
$env:RADAR_HOMEKIT_PATH = $sdk
idf.py -B build-ttgo-homekit -D IDF_TARGET=esp32 -D SDKCONFIG=sdkconfig.ttgo-homekit -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;ttgo.defaults;homekit.defaults" build
idf.py -B build-c3-homekit -D IDF_TARGET=esp32c3 -D SDKCONFIG=sdkconfig.c3-homekit -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;homekit.defaults" build
$env:RADAR_HOMEKIT_PATH = $null
Set-Location ..
python tools/pack_smart_home.py --ttgo firmware/build-ttgo --c3 firmware/build-c3 --ttgo-homekit firmware/build-ttgo-homekit --c3-homekit firmware/build-c3-homekit --sdk $sdk
```

The packer checks each chip, display, profile, partition layout and embedded dashboard. It writes the unpacked installer to `dist/smart-home` and the ZIP to `dist/WiFi-Radar-Smart-Home.zip`. Only the two Apple profiles need the HomeKit SDK. The main release images remain independent.
