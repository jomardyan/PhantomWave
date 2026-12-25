#pragma once

// Optional build-time credentials. Copy to secrets.h locally and keep it private.
// Credentials provisioned over the serial port take precedence over these defaults.
#define RADAR_WIFI_SSID     ""
#define RADAR_WIFI_PASSWORD ""

// Optional local MQTT broker for Home Assistant discovery. Empty disables MQTT.
#define RADAR_MQTT_URI      ""
#define RADAR_MQTT_USERNAME ""
#define RADAR_MQTT_PASSWORD ""
