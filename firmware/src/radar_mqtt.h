#pragma once

#include <stdbool.h>
#include <stdint.h>
bool radar_mqtt_ready(void);

// Call from the IP event handler. Repeated calls on reconnect are harmless.
void radar_mqtt_start(void);

// The sensing task only hands off a snapshot. Send valid=false while the
// baseline is being measured, when the link is stale, or on disconnection.
void radar_mqtt_update(bool valid, bool motion, bool presence, bool scene_changed,
                       int activity, int rssi, int quality, int scene_score, const char *match,
                       bool alert, uint32_t gesture_serial, unsigned gesture);
