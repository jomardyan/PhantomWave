# ESP32 Wi-Fi Radar REST API and WebSocket reference

[Project overview](../README.md) · [Reading the dashboard](GUIDE.md#read-the-dashboard) · [MQTT discovery](MQTT.md)

Use the board’s LAN address in your client. For example, run `curl http://radar.local/api/status` to read a snapshot. Event timestamps count milliseconds since the last boot. The API is unauthenticated. Keep it on a trusted network.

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

POST requests require `Content-Type: application/json`. Browser requests and WebSockets require a matching origin. Use the board IP or `radar.local` on the LAN. A malformed dashboard command returns HTTP 400. An unavailable action, such as training before calibration or testing an unsupported LED, returns 409. See [MQTT and Home Assistant](MQTT.md) for the optional eight-entity local broker integration. It is disabled in the supplied images.

## Snapshot fields for `/api/status` and `/ws`

| Fields | Interpretation |
| --- | --- |
| `state`, `presence`, `sceneChanged`, `sceneScore` | State is `calibrating`, `no_signal`, `motion`, `changed` or `idle`. Check the separate scene flag even during motion. Presence is the recent-motion timer. |
| `quality`, `unstable`, `pps`, `activeBands`, `bins`, `calibrationSamples`, `accepted`, `skipped` | Link diagnostics, active band count, 24 band values, calibration progress in samples and frame counters. |
| `stats` | `motions` and `changes` count starts. `motionMs` includes the current `activeMs`. Subtract `lastMotion` from `uptime` for the age in ms. It is null until first motion. |
| `training` | `human` and `object` counts, `ready`, `mismatch`, `result`, `target`, `prepMs`, `progress`, `match` and `similarity`. Matches are `human`, `object` or `unknown`. |
| `led` | `supported`, `ok`, `testing`, `mode`, `pin`, `brightness`, `heat` and unscaled `red`, `green`, `blue` values. |
| `session`, `events` | Newest first. Update each record by boot session and event `id` as `peak`, `duration`, `match` and `interrupted` can change. Event `at` is uptime in ms and `duration` is in ms. |

Event `type` pairs are `motion` / `idle`, `changed` / `restored`, `calibrating` / `calibrated` and `no_signal` / `recovered`. An interrupted episode may lack a closing event. Count starts to avoid counting the same movement twice.
