# ESP32 Wi-Fi Radar REST API and WebSocket reference

[Project overview](../README.md) · [Reading the dashboard](GUIDE.md#read-the-dashboard) · [System diagnostics](#system-diagnostics) · [MQTT discovery](MQTT.md)

Use the board’s LAN address in your client. For example, run `curl http://radar.local/api/status` to read a snapshot. Event timestamps count milliseconds since the last boot. The API is unauthenticated. Keep it on a trusted network.

| Interface | Purpose |
| --- | --- |
| `GET /api/status` | Read a v3 JSON snapshot with uptime, state, activity, threshold, RSSI, rate, bands, quality, scene, counters, training, LED and recent events. |
| `GET /api/system` | Read a [system snapshot](#system-diagnostics) with CPU, task, memory, flash and board diagnostics. |
| `GET /api/history` | Read `session` and up to 120 `points` ordered oldest first at roughly 500 ms intervals. Each point is `[uptime_ms, activity, rssi_dBm, samples_per_second]`. Activity −1 or RSSI 0 indicates an unavailable value. The parallel `heat` array has 24 band scores per point, or `null` during gaps. |
| `WS /ws` | Get a snapshot approximately four times per second. The browser falls back to HTTP polling. |
| `POST /api/calibrate` | Send `{}` to start a new baseline. |
| `POST /api/settings` | Send `{"sensitivity":65,"hold":30}` to save both settings. |
| `POST /api/train` | Send `{"action":"human"}` or `{"action":"object"}` to begin the countdown. Use `{"action":"cancel"}` to stop an attempt or `{"action":"reset"}` to erase both groups. Monitor `training.result` for the outcome. |
| `POST /api/stealth` | Send `{"level":2}` for standard, 1 for easy, 3 for expert or 0 to stop. A five-second countdown precedes a 20-second round. |
| `POST /api/signatures` | Send `{"action":"record","slot":1,"name":"Double wave"}`. Use slots 1–3 for gestures or 4–6 for disturbances. Also accepts `{"action":"cancel"}`, `{"action":"clear","slot":1}` or `{"action":"reset"}` to clear both libraries. |
| `POST /api/led` | ESP32-S3 only. Send `{"pin":48,"brightness":25}` to save the pin (38 or 48) and brightness (0–100), or `{"test":true}` to start the RGB test. |
| `POST /api/setup/start`, `POST /api/setup/stop` | Send `{}` on the normal LAN to open or close setup. |
| `GET /api/setup/status`, `GET /api/setup/scan`, `POST /api/setup/wifi` | Available only through the setup hotspot. The Wi-Fi form submits an SSID and password as JSON. |

POST requests require `Content-Type: application/json`. Browser requests and WebSockets require a matching origin. Use the board IP or `radar.local` on the LAN. A malformed dashboard command returns HTTP 400. An unavailable action, such as training before calibration or testing an unsupported LED, returns 409. See [MQTT and Home Assistant](MQTT.md) for the optional nine-entity local broker integration. It is disabled in the supplied images.

## Snapshot fields for `/api/status` and `/ws`

The [five firmware targets](GUIDE.md#board-compatibility) share this API. Check `board` for the chip family and `led.supported` before offering RGB controls. Only the ESP32-S3 firmware drives a WS2812-style LED. The flag indicates firmware support. Check the physical LED and pin separately.

| Fields | Interpretation |
| --- | --- |
| `board` | `ESP32`, `ESP32-S2`, `ESP32-S3`, `ESP32-C3` or `ESP32-C6`. The system endpoint uses the same names. |
| `state`, `presence`, `sceneChanged`, `sceneScore` | State is `calibrating`, `no_signal`, `motion`, `changed` or `idle`. Check the separate scene flag even during motion. Presence is the recent-motion timer. |
| `quality`, `unstable`, `pps`, `activeBands`, `bins`, `calibrationSamples`, `accepted`, `skipped` | Link diagnostics, active band count, 24 band values, calibration progress in samples and frame counters. |
| `stats` | `motions` and `changes` count starts. `motionMs` includes the current `activeMs`. Subtract `lastMotion` from `uptime` for the age in ms. It is null until first motion. |
| `training` | `human` and `object` counts, `ready`, `mismatch`, `result`, `target`, `prepMs`, `progress`, `match` and `similarity`. Matches are `human`, `object` or `unknown`. |
| `led` | `supported`, `ok`, `testing`, `mode`, `pin`, `brightness`, `heat` and unscaled `red`, `green`, `blue` values. |
| `linkId`, `mqtt` | Eight hex characters label the board, access point and channel combination. The label is for grouping local data. The Boolean flag reports an active broker connection. |
| `fingerprint` | 24 slow, normalized amplitudes scaled by 100 and clipped to 0–255. Unavailable samples return `null`. |
| `micro` | Up to 32 pairs of `[uptime_ms, signed_contrast]` within the last 1,050 ms, or an empty array. Contrast is the difference of the summed fast-minus-slow residuals in the two band groups, multiplied by 10,000 and divided by 24. Deduplicate overlapping windows by timestamp within a session. |
| `stealth` | `active`, `round`, `level`, `threshold`, `remainingMs`, `peak`, `score` (0–1,000) and `phase`. Phases are `idle`, `ready`, `playing`, `clear`, `detected`, `stopped` and `signal` for interrupted rounds. |
| `signatures` | Capture state, match and filtered alert details as described below. |
| `session`, `events` | Newest first. Update each record by boot session and event `id` as `peak`, `duration`, `match` and `interrupted` can change. Event `at` is uptime in ms and `duration` is in ms. |

Event `type` pairs are `motion` / `idle`, `changed` / `restored`, `calibrating` / `calibrated` and `no_signal` / `recovered`. An interrupted episode may lack a closing event. Count starts to avoid counting the same movement twice. A `motion` entry also includes `pulses` and `dna`, a 24-element array of mean band activity values (0–100).

## System diagnostics

Use `curl http://radar.local/api/system` to request a JSON snapshot. The [System page](GUIDE.md#read-the-system-monitor) polls this endpoint about once a second while visible and running. It builds rolling charts and downloadable reports in the browser. The endpoint returns one sample per request, separate from the motion stream on `/ws`.

| JSON fields | Interpretation |
| --- | --- |
| `board`, `revision`, `cores`, `mhz` | Chip model, chip revision, active FreeRTOS core count and CPU clock in MHz. |
| `version`, `idf`, `reset` | Firmware version, ESP-IDF version and most recent reset cause. |
| `uptime`, `session` | Milliseconds since boot and boot session identifier. Start a fresh series when the session changes. |
| `dieC` | Chip die temperature in °C or `null` when unavailable. |
| `flashBytes`, `configuredBytes` | Physical and firmware-configured capacities in bytes. A larger flash chip can use the 4 MiB layout. `flashBytes` can be `null` if probing fails. |
| `appBytes`, `partitionBytes` | Running application size and partition capacity in bytes. `appBytes` can be `null` if image metadata is unavailable. |
| `heap` | Internal 8-bit heap in bytes. `total` and `free` are current sizes, `minimum` is the lowest free value since boot and `largest` is the largest available contiguous block. |
| `psram` | External memory `total` and `free` in bytes, or `null` if unavailable. |
| `nvs` | Nonvolatile storage entries `used` and `total`, or `null` if unavailable. |
| `taskCount`, `windowMs` | Task count and elapsed time in milliseconds used to estimate CPU activity. |
| `cpu` | Array indexed by core. Use `cores` for the count. Each value estimates non-idle time as a percentage, with `null` for unavailable readings. |
| `tasks` | Up to six busy FreeRTOS tasks, excluding idle tasks. Each object has `name` and `cpu`. A value of 100 means one full core. |

The first request and any request after a gap longer than six seconds establish a new CPU baseline. Read again after about one second for an estimate. Builds without runtime statistics can keep returning unavailable values. Preserve `null` as missing data.

Average the per-core percentages for overall load. For example, `[70,10]` means 40% overall on a two-core chip. Use `windowMs` to weight successive intervals when computing a longer average. The task list covers only the busiest tasks and uses a different scale from the average.

## Recording a gesture or disturbance

Use a name of 1–20 ASCII letters, digits, spaces, hyphens or underscores. Send a flat JSON object smaller than 128 bytes. A successful response acknowledges the command. Watch `signatures.busy`, `slot`, `progress` and `result` through the three-second preparation and eight-second recording. Wait for `accepted` after saving before starting the next example. A weak sample or poor signal requires a retry. The board keeps three examples for each of the six slots in the order shown by `names` and `counts`. Use index zero for slot 1. Check `mismatch` before using a library on a different link.

A `match` value of 0 means no match. For a new match, read the slot number and `similarity` (0–100) once per `sequence` change. Start with the current sequence when connecting or after a new boot to avoid repeating an old action. `alert` reports filtered motion. The `muted` flag and `suppressed` count describe recognized disturbances. Filtering can delay a decision by up to four seconds. The raw state, presence and event history remain available.
