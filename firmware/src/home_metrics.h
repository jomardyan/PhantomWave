#pragma once

#include "hap.h"
#include "home_events.h"

// Append after all existing services and characteristics to preserve their IIDs.
bool home_metrics_add(hap_serv_t *service);

// Called only by the HomeKit publisher. Validity includes the sample age check.
void home_metrics_publish(const home_sample_t *sample, bool valid, bool alerts, uint64_t now_ms);
