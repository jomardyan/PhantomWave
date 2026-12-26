#include "home_metrics.h"

enum { READ_NOTIFY = HAP_CHAR_PERM_PR | HAP_CHAR_PERM_EV, UPDATE_MS = 3000 };

static hap_char_t *activity, *quality, *rssi, *rate, *channel, *motions, *changes, *hold;

static bool append(hap_serv_t *service, hap_char_t **slot, hap_char_t *hc,
                   const char *description, const char *unit, int min, int max)
{
    if (!hc) return false;
    hap_char_add_description(hc, description);
    if (unit) hap_char_add_unit(hc, unit);
    // Keep the full native uint32 range for counters. The SDK takes signed limits.
    if (min < max) hap_char_int_set_constraints(hc, min, max, 1);
    if (hap_serv_add_char(service, hc) != HAP_SUCCESS) {
        hap_char_delete(hc);
        return false;
    }
    *slot = hc;
    return true;
}

bool home_metrics_add(hap_serv_t *service)
{
    // Third-party clients identify these fields by UUID. Keep this order stable.
    return append(service, &activity,
               hap_char_uint8_create("76250DD4-9980-40AF-9674-DBF0785C108B", READ_NOTIFY, 0),
               "Motion Activity", HAP_CHAR_UNIT_PERCENTAGE, 0, 100) &&
           append(service, &quality,
               hap_char_uint8_create("FA4767F2-3CD7-4E8C-AC5C-1BC8F9BBC7FF", READ_NOTIFY, 0),
               "Sample Quality", HAP_CHAR_UNIT_PERCENTAGE, 0, 100) &&
           append(service, &rssi,
               hap_char_int_create("67A504DC-6873-4EA7-959E-AD66972221B5", READ_NOTIFY, 0),
               "Wi-Fi RSSI (dBm)", NULL, INT8_MIN, 0) &&
           append(service, &rate,
               hap_char_uint16_create("47E1A481-25B4-48F1-9D2B-47AEE74A8FA8", READ_NOTIFY, 0),
               "Sample Rate (Hz)", NULL, 0, UINT16_MAX) &&
           append(service, &channel,
               hap_char_uint8_create("05BC7FA7-8A3A-404B-8E7B-27A49707392E", READ_NOTIFY, 0),
               "Wi-Fi Channel", NULL, 0, 14) &&
           append(service, &motions,
               hap_char_uint32_create("A9BA0380-41A9-494B-9968-51A8E52D2B13", READ_NOTIFY, 0),
               "Motion Count", NULL, 0, 0) &&
           append(service, &changes,
               hap_char_uint32_create("C48E0407-0DED-4ADE-B1FA-62758ABD4EA3", READ_NOTIFY, 0),
               "Room Change Count", NULL, 0, 0) &&
           append(service, &hold,
               hap_char_uint8_create("CEEAAB4B-8591-409A-B793-C254E71FAD26", READ_NOTIFY, 0),
               "Occupancy Hold", HAP_CHAR_UNIT_SECONDS, 0, UINT8_MAX);
}

void home_metrics_publish(const home_sample_t *sample, bool valid, bool alerts, uint64_t now_ms)
{
    static uint64_t next_update;
    static bool was_valid, was_reporting;
    const bool reporting = valid && alerts;
    // Clear sensitive fields on the first tick of a pause or outage.
    if (now_ms < next_update && valid == was_valid && reporting == was_reporting) return;
    next_update = now_ms + UPDATE_MS;
    was_valid = valid;
    was_reporting = reporting;

    hap_char_update_val(activity, &(hap_val_t){.u = reporting && sample->activity <= 100 ? sample->activity : 0});
    hap_char_update_val(motions, &(hap_val_t){.u = reporting ? sample->motions : 0});
    hap_char_update_val(changes, &(hap_val_t){.u = reporting ? sample->changes : 0});
    hap_char_update_val(quality, &(hap_val_t){.u = valid && sample->quality <= 100 ? sample->quality : 0});
    hap_char_update_val(rssi, &(hap_val_t){.i = valid && sample->rssi < 0 ? sample->rssi : 0});
    hap_char_update_val(rate, &(hap_val_t){.u = valid ? sample->rate : 0});
    hap_char_update_val(channel, &(hap_val_t){.u = valid && sample->channel <= 14 ? sample->channel : 0});
    hap_char_update_val(hold, &(hap_val_t){.u = sample->hold});
}
