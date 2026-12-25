# Local MQTT and Home Assistant

The [dashboard](../README.md) works with MQTT disabled. Enable MQTT to publish **nine Home Assistant entities** from the ESP32 for local automations or longer history. A separate topic carries gesture events. The supplied images leave MQTT disabled.

## Set up the broker

1. Connect the [Home Assistant MQTT integration](https://www.home-assistant.io/integrations/mqtt/) to your local broker. Leave discovery enabled with the default `homeassistant` prefix.
2. Create `firmware/src/secrets.h` from `firmware/src/secrets.example.h` if it does not exist. Replace the three example MQTT values with your broker address and credentials, then [rebuild and flash the firmware](../README.md#rebuild-from-source). A board provisioned through the hotspot or USB can keep its Wi-Fi entries empty.

   ```c
   #define RADAR_MQTT_URI      "mqtt://broker.example:1883"
   #define RADAR_MQTT_USERNAME "radar"
   #define RADAR_MQTT_PASSWORD "replace-with-your-local-broker-password"
   ```

3. Check **Settings → Devices & services → MQTT** for **Lolisoft WiFi Radar**. Keep the link still during calibration. The entities become available when the sensor has fresh, calibrated readings. Training is optional.

Only use this plaintext MQTT connection on a trusted, isolated LAN. Keep credentials and compiled firmware private. Use a dedicated broker account with publish access only to this device’s topics below. The board does not subscribe to commands. Set `RADAR_MQTT_URI` to an empty string and reflash to disable publishing.

## Interpret the readings

The serial log shows a device ID like `radar_0b0c0d0e0f10`, derived from the station MAC. In the MQTT integration, listen to `lolisoft/+/state` to see live messages.

```json
{"motion":"OFF","presence":"ON","scene_changed":"ON","activity":19,"rssi":-57,"quality":94,"scene_score":68,"match":"unknown","alert":"OFF"}
```

| Home Assistant entity | JSON key | Meaning |
| --- | --- | --- |
| Motion | `motion` | Raw motion before environmental filtering |
| Filtered motion | `alert` | Motion alert after checking trained disturbances |
| Recent motion | `presence` | Motion remains flagged for the configured hold period |
| Scene change | `scene_changed` | The radio path has settled away from its calibrated baseline |
| Activity | `activity` | Relative signal change on a 0–100 scale |
| Sample quality | `quality` | Diagnostic grade from 0 to 100 based on sample rate, packet gaps and calibration noise |
| Scene shift | `scene_score` | Deviation from the calibrated room on a 0–100 scale. A reading near 50 marks the change threshold before the three-second settling check. |
| Motion pattern match | `match` | `human` for a walking pattern, `object` for the trained object action, or `unknown` when no match is available |
| Wi-Fi signal | `rssi` | Received signal strength in dBm |

The four binary fields use `ON` or `OFF`. A moved chair, an opening door or a person can affect the same link. Recent motion can expire while a person sits still. For a light automation, use Motion to turn it on and Recent motion turning `OFF` for the delay. Treat `unavailable` as missing data and check sample quality before interpreting a quiet reading. Quality below 50 indicates an unstable link. Scene change can remain `ON` during later motion.

The [training guide](GUIDE.md#teach-the-board-two-motion-patterns) explains how to collect at least three examples of each action on the same access point and channel. A match can change as a motion ends and may remain visible for up to three seconds afterward. The ESP32 reports `unknown` before training, during recording, on an unstable or mismatched link, and when examples are ambiguous. A match only describes similarity to the two trained actions. One link cannot establish identity or confirm occupancy.

### Choose raw or filtered motion

Existing automations using `motion` keep their original behavior. After [environmental training](GUIDE.md#environmental-learning), `alert` can take up to four seconds to decide whether to pass an event through. A close match to a trained disturbance can leave `alert` at `OFF` while `motion` is `ON`. The recent-motion timer and event log still use raw motion.

With no trained disturbance, during training or a game, or on an incompatible link, `alert` follows raw motion. Compare both entities during normal walks before relying on filtering. A similar movement can suppress a useful alert.

## Trigger a light with a gesture

1. Use **Lab → Gesture control** to [teach slot 1](GUIDE.md#gesture-control) a short action such as a double wave. Test it outside a recording.
2. Listen to `lolisoft/+/gesture` and check the exact device topic. The payload is a single digit, `1`, `2` or `3`, corresponding to the gesture slot. The custom name stays on the device and dashboard.
3. Use a Home Assistant [MQTT trigger](https://www.home-assistant.io/triggers/mqtt/) and [light action](https://www.home-assistant.io/integrations/light/). Replace the example device ID and lamp in this automation.

```yaml
alias: Radar double wave turns on the desk lamp
triggers:
  - trigger: mqtt
    topic: "lolisoft/radar_0b0c0d0e0f10/gesture"
    payload: "1"
actions:
  - action: light.turn_on
    target:
      entity_id: light.desk_lamp
```

Repeated matches leave the lamp on. Gestures can be missed or triggered by other movements. Reserve them for reversible actions and avoid locks, alarms or safety controls. Gesture messages are non-retained, use QoS 0 and have no backlog replay on reconnect. The nine discovery entities remain separate from this event stream.

## Topics and reconnect behavior

| Topic | Content |
| --- | --- |
| `lolisoft/<id>/state` | Live JSON, QoS 0, sent about once per second and on binary or match changes. The broker does not retain readings. |
| `lolisoft/<id>/gesture` | Matched gesture slot `1`, `2` or `3` as plain text, QoS 0, non-retained |
| `lolisoft/<id>/availability` | Retained `online` or `offline`, QoS 1. The broker publishes the offline last will if the board drops out. |
| `homeassistant/binary_sensor/<id>/<key>/config` | Retained discovery for `motion`, `alert`, `presence` and `scene_changed` |
| `homeassistant/sensor/<id>/<key>/config` | Retained discovery for `activity`, `quality`, `scene_score`, `match` and `rssi` |

During calibration or a signal outage the board sends `offline` and stops reporting state. Home Assistant also expires readings after 10 seconds without updates. The board reconnects and republishes discovery automatically, then resumes with the latest reading. Event history stays on the board and in your browser. To retire a device, disconnect it and clear its nine retained discovery messages by publishing an empty retained payload to each exact config topic. Avoid wildcard deletion.
