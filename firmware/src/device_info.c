#include "device_info.h"

#include <inttypes.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "sdkconfig.h"
#include "esp_app_desc.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_image_format.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "nvs.h"
#include "soc/soc_caps.h"

#if SOC_TEMP_SENSOR_SUPPORTED
#include "driver/temperature_sensor.h"
static temperature_sensor_handle_t sensor;
#endif

#define INTERNAL_CAPS (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
#define PSRAM_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

// Only the HTTP task uses this cache. No background polling or image scans.
static struct {
    bool ready;
    esp_chip_info_t chip;
    const char *reset;
    char version[65], idf[65];
    char flash[12], image[12];
    uint32_t configured, partition;
} device;

static const char *reset_name(esp_reset_reason_t reason)
{
    switch (reason) {
    case ESP_RST_POWERON: return "Power on";
    case ESP_RST_EXT: return "External reset";
    case ESP_RST_SW: return "Software restart";
    case ESP_RST_PANIC: return "Crash";
    case ESP_RST_INT_WDT: return "Interrupt watchdog";
    case ESP_RST_TASK_WDT: return "Task watchdog";
    case ESP_RST_WDT: return "Watchdog";
    case ESP_RST_DEEPSLEEP: return "Deep sleep wake";
    case ESP_RST_BROWNOUT: return "Brownout";
    case ESP_RST_SDIO: return "SDIO reset";
    case ESP_RST_USB: return "USB reset";
    case ESP_RST_JTAG: return "JTAG reset";
    case ESP_RST_EFUSE: return "eFuse error";
    case ESP_RST_PWR_GLITCH: return "Power glitch";
    case ESP_RST_CPU_LOCKUP: return "CPU lockup";
    default: return "Unknown";
    }
}

// Both app descriptor version fields hold up to 32 bytes including any NUL.
// Escape quotes and backslashes even for custom build tags.
static void version_text(char out[65], const char in[32])
{
    for (size_t i = 0; i < 32 && in[i]; ++i) {
        unsigned char c = in[i];
        if (c == '"' || c == '\\') *out++ = '\\';
        *out++ = (c >= 32 && c <= 126) ? (char)c : '?';
    }
    *out = '\0';
}

static void init_device(void)
{
    esp_chip_info(&device.chip);
    device.reset = reset_name(esp_reset_reason());
    const esp_app_desc_t *app = esp_app_get_description();
    version_text(device.version, app->version);
    version_text(device.idf, app->idf_ver);

    uint32_t size;
    if (esp_flash_get_physical_size(NULL, &size) == ESP_OK && size) {
        snprintf(device.flash, sizeof(device.flash), "%" PRIu32, size);
    }
    if (esp_flash_get_size(NULL, &device.configured) != ESP_OK) {
        // ESPTOOLPY_FLASHSIZE is a string in MiB, e.g. "4MB".
        device.configured = strtoul(CONFIG_ESPTOOLPY_FLASHSIZE, NULL, 10) * 1024U * 1024U;
    }

    const esp_partition_t *running = esp_ota_get_running_partition();
    if (running) {
        device.partition = running->size;
        const esp_partition_pos_t pos = {.offset = running->address, .size = running->size};
        esp_image_metadata_t meta;
        // Parse segment headers once, without re-reading the whole app to verify it.
        if (esp_image_get_metadata(&pos, &meta) == ESP_OK &&
            meta.image_len && meta.image_len <= running->size) {
            snprintf(device.image, sizeof(device.image), "%" PRIu32, meta.image_len);
        }
    }

#if SOC_TEMP_SENSOR_SUPPORTED
    const temperature_sensor_config_t config = TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80);
    if (temperature_sensor_install(&config, &sensor) != ESP_OK) sensor = NULL;
#endif
    device.ready = true;
}

static void read_temperature(char out[16])
{
#if SOC_TEMP_SENSOR_SUPPORTED
    if (sensor && temperature_sensor_enable(sensor) == ESP_OK) {
        float c;
        esp_err_t result = temperature_sensor_get_celsius(sensor, &c);
        temperature_sensor_disable(sensor);
        if (result == ESP_OK && isfinite(c)) {
            int tenths = (int)lroundf(c * 10);
            snprintf(out, 16, "%s%d.%d", tenths < 0 ? "-" : "",
                     abs(tenths / 10), abs(tenths % 10));
        }
    }
#else
    (void)out;
#endif
}

int device_info_json(char *buf, size_t capacity)
{
    if (!buf || !capacity) return -1;
    if (!device.ready) init_device();

    char die[16] = "null", psram[48] = "null", nvs[48] = "null";
    read_temperature(die);

    // NVS statistics are in-memory entry counts, not bytes or stored values.
    nvs_stats_t stats;
    if (nvs_get_stats(NULL, &stats) == ESP_OK) {
        snprintf(nvs, sizeof(nvs), "{\"used\":%zu,\"total\":%zu}",
                 stats.used_entries, stats.total_entries);
    }
    size_t external = heap_caps_get_total_size(PSRAM_CAPS);
    if (external) {
        snprintf(psram, sizeof(psram), "{\"total\":%zu,\"free\":%zu}",
                 external, heap_caps_get_free_size(PSRAM_CAPS));
    }
    multi_heap_info_t heap;
    heap_caps_get_info(&heap, INTERNAL_CAPS);
    int n = snprintf(buf, capacity,
        "\"board\":\"%s\",\"revision\":%u,\"cores\":%u,\"mhz\":%d,"
        "\"version\":\"%s\",\"idf\":\"%s\",\"reset\":\"%s\",\"dieC\":%s,"
        "\"flashBytes\":%s,\"configuredBytes\":%" PRIu32 ","
        "\"appBytes\":%s,\"partitionBytes\":%" PRIu32 ","
        "\"heap\":{\"total\":%zu,\"free\":%zu,\"minimum\":%zu,\"largest\":%zu},"
        "\"psram\":%s,\"nvs\":%s",
        device.chip.model == CHIP_ESP32S3 ? "ESP32-S3" : "ESP32",
        (unsigned)device.chip.revision, (unsigned)device.chip.cores, CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ,
        device.version, device.idf, device.reset, die,
        device.flash[0] ? device.flash : "null", device.configured,
        device.image[0] ? device.image : "null", device.partition,
        heap_caps_get_total_size(INTERNAL_CAPS), heap.total_free_bytes,
        heap.minimum_free_bytes, heap.largest_free_block, psram, nvs);
    return n >= 0 && (size_t)n < capacity ? n : -1;
}
