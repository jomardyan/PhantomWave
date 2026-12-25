#pragma once

#include "sdkconfig.h"

// Standard development-board boot strap. Do not configure GPIO0 on C3/C6.
#if CONFIG_IDF_TARGET_ESP32
#define RADAR_BOARD "ESP32"
#define RADAR_BOOT_PIN 0
#elif CONFIG_IDF_TARGET_ESP32S2
#define RADAR_BOARD "ESP32-S2"
#define RADAR_BOOT_PIN 0
#elif CONFIG_IDF_TARGET_ESP32S3
#define RADAR_BOARD "ESP32-S3"
#define RADAR_BOOT_PIN 0
#elif CONFIG_IDF_TARGET_ESP32C3
#define RADAR_BOARD "ESP32-C3"
#define RADAR_BOOT_PIN 9
#elif CONFIG_IDF_TARGET_ESP32C6
#define RADAR_BOARD "ESP32-C6"
#define RADAR_BOOT_PIN 9
#else
#error "WiFi Radar requires ESP32, ESP32-S2, ESP32-S3, ESP32-C3 or ESP32-C6."
#endif

#if !CONFIG_ESP_WIFI_CSI_ENABLED
#error "Enable CONFIG_ESP_WIFI_CSI_ENABLED in the ESP-IDF project configuration."
#endif
