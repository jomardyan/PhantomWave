#pragma once
#include <stdbool.h>

// Requires NVS and the default ESP event loop. UART0 is the board's USB bridge.
void radar_provision_init(void);
bool radar_credentials(char ssid[33], char password[65]);
// Persist a successfully tested network for the next boot. Never expose a readback API.
bool radar_store_credentials(const char *ssid, const char *password);
