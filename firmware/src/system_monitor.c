#include "system_monitor.h"
#include "cpu_meter.h"
#include "device_info.h"
#include <inttypes.h>
#include <stdio.h>
#include "esp_timer.h"
#include "esp_ipc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"

static cpu_meter_t meter;
static unsigned task_count;

#if CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS && CONFIG_FREERTOS_RUN_TIME_STATS_USING_ESP_TIMER
static TaskStatus_t tasks[CPU_MAX_ROWS];
static cpu_row_t rows[CPU_MAX_ROWS];

#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
// IDF accounts for a task's current slice when it switches out. A brief IPC
// callback ensures even an otherwise idle second core has a fresh counter.
static void sample_boundary(void *arg) { (void)arg; }
#endif

static void sample(uint64_t now)
{
    if (meter.at && now - meter.at < CPU_REFRESH_US) return;
    TaskHandle_t idle[CONFIG_FREERTOS_NUMBER_OF_CORES];
    for (unsigned i = 0; i < CONFIG_FREERTOS_NUMBER_OF_CORES; ++i) {
        idle[i] = xTaskGetIdleTaskHandleForCore(i);
    }
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
    if (esp_ipc_call_blocking(1 - xPortGetCoreID(), sample_boundary, NULL) != ESP_OK) {
        cpu_update(&meter, now, NULL, 0);
        return;
    }
#endif
    // Scratch buffers are static. Only the HTTP task calls this function.
    unsigned count = uxTaskGetSystemState(tasks, CPU_MAX_ROWS, NULL);
    now = esp_timer_get_time();
    task_count = count ? count : uxTaskGetNumberOfTasks();
    for (unsigned i = 0; i < count; ++i) {
        int core = -1;
        for (unsigned j = 0; j < CONFIG_FREERTOS_NUMBER_OF_CORES; ++j) {
            if (tasks[i].xHandle == idle[j]) core = j;
        }
        rows[i] = (cpu_row_t){tasks[i].xTaskNumber, (uint32_t)tasks[i].ulRunTimeCounter, core};
    }
    cpu_update(&meter, now, rows, count);
}

static const char *task_label(uint32_t id, char fallback[24])
{
    // Do not dereference pcTaskName after a snapshot. A task may have exited.
    // Only public task labels appear in diagnostics. Unknowns use scheduler IDs.
    static const char *const known[] = {
        "httpd", "wifi", "tiT", "radar_sensor", "radar_led", "esp_timer", "ping",
        "radar_network", "radar_usb", "radar_mqtt", "radar_storage", "sys_evt",
        "Tmr Svc", "mdns", "ipc0", "ipc1"
    };
    for (unsigned i = 0; i < meter.count; ++i) {
        if (tasks[i].xTaskNumber != id) continue;
        for (unsigned j = 0; j < sizeof(known) / sizeof(*known); ++j) {
            if (xTaskGetHandle(known[j]) == tasks[i].xHandle) return known[j];
        }
        break;
    }
    snprintf(fallback, 24, "Task %" PRIu32, id);
    return fallback;
}
#else
static void sample(uint64_t now)
{
    task_count = uxTaskGetNumberOfTasks();
    cpu_update(&meter, now, NULL, 0);
}
static const char *task_label(uint32_t id, char fallback[24]) { return ""; }
#endif

size_t system_monitor_json(char *buf, size_t capacity, uint32_t session)
{
    size_t written = 0;
#define ADD(...) do { \
    int n = snprintf(buf + written, capacity - written, __VA_ARGS__); \
    if (n < 0 || (size_t)n >= capacity - written) return 0; \
    written += (size_t)n; \
} while (0)
    ADD("{");
    int n = device_info_json(buf + written, capacity - written);
    if (n < 0) return 0;
    written += (size_t)n;
    sample(esp_timer_get_time());
    ADD(",\"session\":%" PRIu32 ",\"uptime\":%" PRIu64 ",\"taskCount\":%u,\"windowMs\":%u,\"cpu\":[",
        session, (uint64_t)esp_timer_get_time() / 1000, task_count, meter.window_ms);
    for (unsigned i = 0; i < CONFIG_FREERTOS_NUMBER_OF_CORES; ++i) {
        if (i) ADD(",");
        int load = meter.load[i];
        if (load < 0) ADD("null");
        else ADD("%d.%d", load / 10, load % 10);
    }
    ADD("],\"tasks\":[");
    for (unsigned i = 0; i < meter.ranked; ++i) {
        char fallback[24];
        unsigned value = meter.top[i].permille;
        ADD("%s{\"name\":\"%s\",\"cpu\":%u.%u}", i ? "," : "",
            task_label(meter.top[i].id, fallback), value / 10, value % 10);
    }
    ADD("]}");
#undef ADD
    return written;
}
