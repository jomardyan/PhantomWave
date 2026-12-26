#include "radar_homekit.h"
#include "home_metrics.h"
#include "radar_target.h"
#include "portal.h"

#include <stdio.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hap.h"
#include "hap_apple_chars.h"
#include "hap_apple_servs.h"
#include "mdns.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "radar.h"

#if CONFIG_HAP_HTTP_SERVER_PORT == 80 || CONFIG_HAP_HTTP_CONTROL_PORT == 32768
#error "Use homekit.defaults with a separate SDKCONFIG for the Apple Home profile"
#endif

static const char *TAG = "homekit";
enum { SERVICE_REVISION = 4, TITLE_BYTES = 64 };
typedef struct {
    char *name;
    const char *storage_key;
    hap_char_t *value, *title;
    home_control_id_t command;
    uint8_t page;
    int64_t pulse_until;
} home_control_t;

static home_control_t display_switch = {.name="Radar Display", .storage_key="display_title", .command=HOME_DISPLAY};
static home_control_t filter_switch = {.name="Noise Filter", .storage_key="filter_title", .command=HOME_FILTER};
static home_control_t calibration_switch = {.name="Calibrate Radar", .storage_key="cal_title", .command=HOME_CALIBRATE};
static home_control_t alerts_switch = {.name="Radar Alerts", .storage_key="alerts_title", .command=HOME_ALERTS};
static home_control_t primary = {.name="Motion", .storage_key="motion_title", .command=HOME_READONLY};
static home_control_t strong = {.name="Strong Motion", .storage_key="strong_title", .command=HOME_READONLY};
static home_control_t change = {.name="Room Change", .storage_key="change_title", .command=HOME_READONLY};
static hap_char_t *strong_active, *strong_fault, *change_active, *change_fault;
#if CONFIG_RADAR_TTGO_DISPLAY
static const bool has_pages = true;
static home_control_t rotate_switch = {.name="Auto Rotate", .storage_key="rotate_title", .command=HOME_ROTATE};
static home_control_t pages[] = {
    {.name="Show Activity", .storage_key="page0_title", .command=HOME_PAGE, .page=0},
    {.name="Show Heatmap", .storage_key="page1_title", .command=HOME_PAGE, .page=1},
    {.name="Show Stats", .storage_key="page2_title", .command=HOME_PAGE, .page=2}
};
#else
static const bool has_pages = false;
#endif
static hap_char_t *detected, *active, *fault;
static hap_char_t *occupied, *occupancy_active, *occupancy_fault;
static home_control_t gestures[] = {
    {.name="Gesture 1", .storage_key="gesture1_title", .command=HOME_READONLY},
    {.name="Gesture 2", .storage_key="gesture2_title", .command=HOME_READONLY},
    {.name="Gesture 3", .storage_key="gesture3_title", .command=HOME_READONLY}
};
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static bool ready, paired, requested;
static home_settings_t settings;
static int64_t visible_until, identify_until;
static char accessory[24];
static char pin[11];
static home_sample_t latest;
static home_output_t reading;
static uint32_t saved_options;
static bool revision_changed;

radar_homekit_status_t radar_homekit_status(void)
{
    portENTER_CRITICAL(&lock);
    radar_homekit_status_t snapshot = {
        .ready = ready, .paired = paired, .display = settings.display, .filter = settings.filter,
        .valid = reading.valid, .motion = reading.motion, .occupied = reading.occupied,
        .strong = reading.strong, .changed = reading.changed, .alerts = settings.alerts,
        .rotate = settings.rotate, .page = settings.page, .rotate_seconds = settings.rotate_seconds,
        .strong_threshold = settings.strong_threshold, .calibrating = latest.calibrating
    };
    if (ready) memcpy(snapshot.accessory, accessory, sizeof(accessory));
    portEXIT_CRITICAL(&lock);
    return snapshot;
}

bool radar_homekit_display_on(void)
{
    portENTER_CRITICAL(&lock);
    bool on = settings.display;
    portEXIT_CRITICAL(&lock);
    return on;
}

void radar_homekit_wake(void)
{
    portENTER_CRITICAL(&lock);
    settings.display = true;
    portEXIT_CRITICAL(&lock);
}

int radar_homekit_page(void)
{
    portENTER_CRITICAL(&lock);
    int page = settings.page;
    portEXIT_CRITICAL(&lock);
    return page;
}

bool radar_homekit_set(home_control_id_t control, int value)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    bool available = ready && latest.linked;
    if (available && control != HOME_CALIBRATE) {
        available = home_settings_set(&settings, control, value, now / 1000);
        if (available && !settings.alerts)
            reading = (home_output_t){.valid = reading.valid};
    }
    portEXIT_CRITICAL(&lock);
    if (!available || control != HOME_CALIBRATE) return available;
    if (value != 1 || !radar_try_calibrate()) return false;
    portENTER_CRITICAL(&lock);
    calibration_switch.pulse_until = now + 750000;
    portEXIT_CRITICAL(&lock);
    return true;
}
// Sensor and display tasks only copy small snapshots. HomeKit calls can do
// network I/O and belong in the publisher task.
void radar_homekit_update(const home_sample_t *sample)
{
    portENTER_CRITICAL(&lock);
    latest = *sample;
    portEXIT_CRITICAL(&lock);
}

void radar_homekit_show(void)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    requested = true;
    visible_until = now + (paired ? 4000000 : 60000000);
    portEXIT_CRITICAL(&lock);
}

bool radar_homekit_screen(char text[11])
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    // Identify is remotely callable. Only a physical button may reveal a PIN.
    bool show = now < visible_until;
    bool identify = now < identify_until;
    if (show && ready && !paired) memcpy(text, pin, sizeof(pin));
    else if (show) strcpy(text, paired ? "Paired" : "Starting");
    else if (identify) strcpy(text, "Identify");
    portEXIT_CRITICAL(&lock);
    return show || identify;
}

static int identify(hap_acc_t *acc)
{
    int64_t end = esp_timer_get_time() + 3000000;
    portENTER_CRITICAL(&lock);
    identify_until = end;
    portEXIT_CRITICAL(&lock);
    return HAP_SUCCESS;
}

bool radar_homekit_reset_pairings(void)
{
    portENTER_CRITICAL(&lock);
    bool can_reset = ready && paired;
    portEXIT_CRITICAL(&lock);
    return can_reset && hap_reset_pairings() == HAP_SUCCESS;
}

static bool setup_credentials(void)
{
    // Wi-Fi is running. Generate a fresh random PIN on every boot, excluding
    // the reserved repeated and sequential values. Never log or persist it.
    uint32_t n;
    do {
        n = esp_random();
    } while (n >= 4200000000U || (n % 100000000U) % 11111111U == 0 ||
             n % 100000000U == 12345678U || n % 100000000U == 87654321U);
    n %= 100000000U;
    snprintf(pin, sizeof(pin), "%03u-%02u-%03u",
             (unsigned)(n / 100000), (unsigned)(n / 1000 % 100), (unsigned)(n % 1000));
    hap_set_setup_code(pin);

    // The setup identifier is persistent and independent of the PIN.
    char id[5] = {0};
    nvs_handle_t handle;
    if (nvs_open_from_partition("homekit", "radar_hap", NVS_READWRITE, &handle) != ESP_OK)
        return false;
    size_t size = sizeof(id);
    esp_err_t err = nvs_get_str(handle, "setup_id", id, &size);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        for (int i = 0; i < 4; ++i) id[i] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"[esp_random() % 36];
        err = nvs_set_str(handle, "setup_id", id);
        if (err == ESP_OK) err = nvs_commit(handle);
    }
    uint8_t rev = 0;
    nvs_get_u8(handle, "service_rev", &rev);
    revision_changed = rev != SERVICE_REVISION;
    uint8_t legacy = 3;
    nvs_get_u8(handle, "options", &legacy);
    nvs_get_u32(handle, "settings", &saved_options);
    home_settings_t initial = home_settings_load(has_pages, legacy, saved_options);
    portENTER_CRITICAL(&lock);
    settings = initial;
    portEXIT_CRITICAL(&lock);
    nvs_close(handle);
    return err == ESP_OK && hap_set_setup_id(id) == HAP_SUCCESS;
}

static bool store_settings(uint32_t value, bool revision)
{
    nvs_handle_t handle;
    if (nvs_open_from_partition("homekit", "radar_hap", NVS_READWRITE, &handle) != ESP_OK)
        return false;
    esp_err_t err = revision ? nvs_set_u8(handle, "service_rev", SERVICE_REVISION)
                             : nvs_set_u32(handle, "settings", value);
    bool saved = err == ESP_OK && nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    return saved;
}

// Home may ignore a service's read-only Name and use Configured Name (E3)
// instead. Add it after all services so existing automations keep their IIDs.
static int write_control(hap_write_data_t writes[], int count, void *serv_priv, void *write_priv);

static bool add_control_title(home_control_t *sw)
{
    char text[TITLE_BYTES + 1];
    size_t size = sizeof(text);
    nvs_handle_t handle;
    if (nvs_open_from_partition("homekit", "radar_hap", NVS_READONLY, &handle) != ESP_OK)
        return false;
    esp_err_t err = nvs_get_str(handle, sw->storage_key, text, &size);
    nvs_close(handle);
    char *name = err == ESP_OK && text[0] ? text : sw->name;
    sw->title = hap_char_string_create("E3", HAP_CHAR_PERM_PR | HAP_CHAR_PERM_PW | HAP_CHAR_PERM_EV, name);
    if (!sw->title) return false;
    hap_char_string_set_maxlen(sw->title, TITLE_BYTES);
    hap_serv_t *service = hap_char_get_parent(sw->value);
    hap_serv_set_priv(service, sw);
    hap_serv_set_write_cb(service, write_control);
    return hap_serv_add_char(service, sw->title) == HAP_SUCCESS;
}

static int rename_control(home_control_t *sw, hap_val_t *value)
{
    if (!value->s || strlen(value->s) > TITLE_BYTES) return HAP_STATUS_VAL_INVALID;
    // An empty user override restores the descriptive factory name.
    hap_val_t name = {.s = *value->s ? value->s : sw->name};
    if (hap_char_update_val(sw->title, &name) != HAP_SUCCESS) return HAP_STATUS_VAL_INVALID;
    nvs_handle_t handle;
    if (nvs_open_from_partition("homekit", "radar_hap", NVS_READWRITE, &handle) != ESP_OK)
        return HAP_STATUS_COMM_ERR;
    bool saved = nvs_set_str(handle, sw->storage_key, name.s) == ESP_OK && nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    return saved ? HAP_STATUS_SUCCESS : HAP_STATUS_COMM_ERR;
}

static int write_control(hap_write_data_t writes[], int count, void *serv_priv, void *write_priv)
{
    home_control_t *sw = serv_priv;
    int result = HAP_SUCCESS;
    for (int i = 0; i < count; ++i) {
        hap_write_data_t *w = &writes[i];
        if (w->hc == sw->title) {
            *w->status = rename_control(sw, &w->val);
            if (*w->status != HAP_STATUS_SUCCESS) result = HAP_FAIL;
            continue;
        }
        if (w->hc != sw->value || sw->command == HOME_READONLY) {
            *w->status = HAP_STATUS_RES_ABSENT;
            result = HAP_FAIL;
            continue;
        }
        bool pulse = sw->command == HOME_PAGE || sw->command == HOME_CALIBRATE;
        int value = sw->command == HOME_PAGE ? sw->page : w->val.b;
        if ((!pulse || w->val.b) && !radar_homekit_set(sw->command, value)) {
            *w->status = HAP_STATUS_RES_BUSY;
            result = HAP_FAIL;
            continue;
        }
        if (pulse) {
            int64_t end = w->val.b ? esp_timer_get_time() + 750000 : 0;
            portENTER_CRITICAL(&lock);
            sw->pulse_until = end;
            portEXIT_CRITICAL(&lock);
        }
        hap_char_update_val(w->hc, &w->val);
        *w->status = HAP_STATUS_SUCCESS;
    }
    return result;
}

static bool add_switch(hap_acc_t *acc, home_control_t *sw, bool initial)
{
    hap_serv_t *s = hap_serv_switch_create(initial);
    if (!s || hap_serv_add_char(s, hap_char_name_create(sw->name)) != HAP_SUCCESS) return false;
    sw->value = hap_serv_get_char_by_uuid(s, HAP_CHAR_UUID_ON);
    return sw->value && hap_acc_add_serv(acc, s) == HAP_SUCCESS;
}

static bool add_gestures(hap_acc_t *acc)
{
    hap_serv_t *label = hap_serv_service_label_create(1); // numbered buttons
    if (!label || hap_acc_add_serv(acc, label) != HAP_SUCCESS) return false;
    for (unsigned i = 0; i < 3; ++i) {
        hap_serv_t *s = hap_serv_stateless_programmable_switch_create(0);
        if (!s || hap_serv_add_char(s, hap_char_service_label_index_create(i + 1)) != HAP_SUCCESS ||
            hap_serv_add_char(s, hap_char_name_create(gestures[i].name)) != HAP_SUCCESS ||
            hap_serv_link_serv(s, label) != HAP_SUCCESS ||
            hap_acc_add_serv(acc, s) != HAP_SUCCESS) return false;
        gestures[i].value = hap_serv_get_char_by_uuid(s, HAP_CHAR_UUID_PROGRAMMABLE_SWITCH_EVENT);
        if (!gestures[i].value) return false;
        hap_char_int_set_constraints(gestures[i].value, 0, 0, 1);
        hap_char_add_valid_vals(gestures[i].value, (const uint8_t[]){0}, 1);
    }
    return true;
}

static bool add_sensor(hap_acc_t *acc, home_control_t *item, bool contact,
                       hap_char_t **enabled, hap_char_t **error)
{
    hap_serv_t *s = contact ? hap_serv_contact_sensor_create(0) : hap_serv_motion_sensor_create(false);
    if (!s) return false;
    item->value = hap_serv_get_char_by_uuid(s, contact ? HAP_CHAR_UUID_CONTACT_SENSOR_STATE :
                                                       HAP_CHAR_UUID_MOTION_DETECTED);
    *enabled = hap_char_status_active_create(false);
    *error = hap_char_status_fault_create(1);
    return item->value && *enabled && *error &&
           hap_serv_add_char(s, hap_char_name_create(item->name)) == HAP_SUCCESS &&
           hap_serv_add_char(s, *enabled) == HAP_SUCCESS && hap_serv_add_char(s, *error) == HAP_SUCCESS &&
           hap_acc_add_serv(acc, s) == HAP_SUCCESS && add_control_title(item);
}

static bool add_monitoring(hap_acc_t *acc, const radar_homekit_status_t *state)
{
    // Keep every characteristic from the previous profile at its existing IID.
    primary.value = detected;
    hap_serv_t *motion = hap_char_get_parent(detected);
    if (hap_serv_add_char(motion, hap_char_name_create(primary.name)) != HAP_SUCCESS ||
        !add_control_title(&primary) ||
        !add_sensor(acc, &strong, false, &strong_active, &strong_fault) ||
        !add_sensor(acc, &change, true, &change_active, &change_fault) ||
        !add_switch(acc, &alerts_switch, state->alerts) || !add_control_title(&alerts_switch))
        return false;
#if CONFIG_RADAR_TTGO_DISPLAY
    if (!add_switch(acc, &rotate_switch, state->rotate) || !add_control_title(&rotate_switch))
        return false;
    for (unsigned i = 0; i < 3; ++i)
        if (!add_switch(acc, &pages[i], false) || !add_control_title(&pages[i])) return false;
#endif
    return home_metrics_add(motion);
}

static bool start_accessory(void)
{
    // Refuse to run against the radar's own NVS, even with custom defaults.
    if (strcmp(CONFIG_HAP_PLATFORM_DEF_NVS_RUNTIME_PARTITION, "homekit") ||
        nvs_flash_init_partition("homekit") != ESP_OK) return false;
    uint8_t mac[6];
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) return false;
    static char serial[20];
    snprintf(accessory, sizeof(accessory), "WiFi Radar %02X%02X", mac[4], mac[5]);
    snprintf(serial, sizeof(serial), "RADAR-%02X%02X%02X", mac[3], mac[4], mac[5]);
    hap_cfg_t options;
    if (hap_get_config(&options) != HAP_SUCCESS) return false;
    options.max_event_notif_chars = 48;
    if (hap_set_config(&options) != HAP_SUCCESS ||
        hap_init(HAP_TRANSPORT_WIFI) != HAP_SUCCESS || !setup_credentials()) return false;
    hap_acc_cfg_t cfg = {
        .name = accessory, .manufacturer = "Lolisoft", .model = "WiFi Radar",
        .serial_num = serial, .fw_rev = (char *)esp_app_get_description()->version,
        .pv = "1.1", .identify_routine = identify, .cid = HAP_CID_SENSOR
    };
    hap_acc_t *acc = hap_acc_create(&cfg);
    hap_serv_t *service = hap_serv_motion_sensor_create(false);
    if (!acc || !service) return false;
    hap_serv_mark_primary(service);
    detected = hap_serv_get_char_by_uuid(service, HAP_CHAR_UUID_MOTION_DETECTED);
    active = hap_char_status_active_create(false);
    fault = hap_char_status_fault_create(1);
    if (!detected || !active || !fault ||
        hap_serv_add_char(service, active) != HAP_SUCCESS ||
        hap_serv_add_char(service, fault) != HAP_SUCCESS ||
        hap_acc_add_serv(acc, service) != HAP_SUCCESS) return false;

    service = hap_serv_occupancy_sensor_create(0);
    if (!service) return false;
    occupied = hap_serv_get_char_by_uuid(service, HAP_CHAR_UUID_OCCUPANCY_DETECTED);
    occupancy_active = hap_char_status_active_create(false);
    occupancy_fault = hap_char_status_fault_create(1);
    radar_homekit_status_t state = radar_homekit_status();
    if (!occupied || !occupancy_active || !occupancy_fault ||
        hap_serv_add_char(service, hap_char_name_create("Occupancy")) != HAP_SUCCESS ||
        hap_serv_add_char(service, occupancy_active) != HAP_SUCCESS ||
        hap_serv_add_char(service, occupancy_fault) != HAP_SUCCESS ||
        hap_acc_add_serv(acc, service) != HAP_SUCCESS ||
        !add_switch(acc, &display_switch, state.display) ||
        !add_switch(acc, &filter_switch, state.filter) ||
        !add_switch(acc, &calibration_switch, false) ||
        !add_gestures(acc) || !add_control_title(&display_switch) ||
        !add_control_title(&filter_switch) || !add_control_title(&calibration_switch)) return false;
    for (unsigned i = 0; i < 3; ++i)
        if (!add_control_title(&gestures[i])) return false;
    if (!add_monitoring(acc, &state)) return false;
    hap_add_accessory(acc);
    int result = hap_start();
    // HAP shares the existing mDNS responder and sets a default hostname.
    mdns_hostname_set(RADAR_HOST);
    return result == HAP_SUCCESS;
}

static void publish_task(void *arg)
{
    bool started = false;
    home_events_t events = {0};
    int64_t save_after = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(200));
        portENTER_CRITICAL(&lock);
        home_sample_t sample = latest;
        portEXIT_CRITICAL(&lock);
        if (!started) {
            if (!sample.linked || portal_active()) continue;
            if (!start_accessory()) {
                ESP_LOGE(TAG, "Apple Home unavailable, local sensing continues");
                vTaskDelete(NULL);
                return;
            }
            started = true;
            ESP_LOGI(TAG, "Apple Home motion sensor ready with strong motion, room change and telemetry");
            continue;
        }
        if (revision_changed && hap_update_config_number() == HAP_SUCCESS) {
            revision_changed = false;
            if (!store_settings(0, true)) ESP_LOGW(TAG, "Could not save service revision");
        }
        bool now_paired = hap_get_paired_controller_count() > 0;
        int64_t now = esp_timer_get_time();
        portENTER_CRITICAL(&lock);
        if (ready && now_paired != paired) visible_until = now_paired ? now + 4000000 : 0;
        paired = now_paired;
        ready = true;
        bool announce = requested && !paired;
        requested = false;
        home_settings_tick(&settings, sample.linked && !sample.calibrating &&
                           now >= visible_until && now >= identify_until, now / 1000);
        home_settings_t cfg = settings;
        bool calibrating = now < calibration_switch.pulse_until;
#if CONFIG_RADAR_TTGO_DISPLAY
        bool pressed[3];
        for (unsigned i = 0; i < 3; ++i) pressed[i] = now < pages[i].pulse_until;
#endif
        home_output_t out = home_events_step(&events, &sample, now / 1000, paired, cfg.filter,
                                             cfg.alerts, cfg.strong_threshold);
        reading = out;
        portEXIT_CRITICAL(&lock);
        if (announce) hap_pair_setup_re_enable();
        hap_char_t *enabled[] = {active, occupancy_active, strong_active, change_active};
        hap_char_t *errors[] = {fault, occupancy_fault, strong_fault, change_fault};
        for (unsigned i = 0; i < 4; ++i) {
            hap_char_update_val(enabled[i], &(hap_val_t){.b = out.valid && cfg.alerts});
            hap_char_update_val(errors[i], &(hap_val_t){.u = out.valid ? 0 : 1});
        }
        hap_char_update_val(detected, &(hap_val_t){.b = out.motion});
        hap_char_update_val(occupied, &(hap_val_t){.u = out.occupied});
        hap_char_update_val(strong.value, &(hap_val_t){.b = out.strong});
        hap_char_update_val(change.value, &(hap_val_t){.u = out.changed});
        hap_char_update_val(alerts_switch.value, &(hap_val_t){.b = cfg.alerts});
        hap_char_update_val(display_switch.value, &(hap_val_t){.b = cfg.display});
        hap_char_update_val(filter_switch.value, &(hap_val_t){.b = cfg.filter});
        hap_char_update_val(calibration_switch.value, &(hap_val_t){.b = calibrating});
#if CONFIG_RADAR_TTGO_DISPLAY
        hap_char_update_val(rotate_switch.value, &(hap_val_t){.b = cfg.rotate});
        for (unsigned i = 0; i < 3; ++i)
            hap_char_update_val(pages[i].value, &(hap_val_t){.b = pressed[i]});
#endif
        home_metrics_publish(&sample, out.valid, cfg.alerts, now / 1000);
        // Stateless buttons send a notification on every update, including repeated presses.
        if (out.gesture) hap_char_update_val(gestures[out.gesture - 1].value, &(hap_val_t){.u = 0});
        uint32_t options = home_settings_pack(&cfg);
        if (options == saved_options) save_after = 0;
        else if (!save_after) save_after = now + 1000000;
        else if (now >= save_after) {
            if (store_settings(options, false)) saved_options = options;
            save_after = now + 10000000;
        }
    }
}

void radar_homekit_start(void)
{
    portENTER_CRITICAL(&lock);
    settings = home_settings_load(has_pages, 3, 0);
    portEXIT_CRITICAL(&lock);
    if (xTaskCreate(publish_task, "radar_home", 6144, NULL, 2, NULL) != pdPASS)
        ESP_LOGE(TAG, "Could not start Apple Home task");
}
