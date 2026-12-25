#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CSI_IQ_BYTES 128u

// HT-SIG as returned in rx_ctrl.he_siga1 for an HT packet on ESP32-C6.
bool csi_ht20_valid(uint32_t ht_sig, size_t length);

// After validating the frame, copy its first 64 complex carriers to the
// detector's order (DC, positive, negative). No allocations in the callback.
void csi_copy_iq(int8_t *dst, const int8_t *src, bool dc_centered);
