#include "csi_format.h"

#include <string.h>

bool csi_ht20_valid(uint32_t ht_sig, size_t length)
{
    const bool wide = (ht_sig & (1u << 7)) != 0;
    const unsigned stbc = (ht_sig >> 28) & 3u;
    // An HT40 frame and an HT20 frame with STBC can both be 256 bytes.
    return !wide && length == (stbc ? 2u : 1u) * CSI_IQ_BYTES;
}

void csi_copy_iq(int8_t *dst, const int8_t *src, bool dc_centered)
{
    if (dc_centered) {
        // C6 HT-LTF runs from -32 through +31. Leave the second LTF (STBC)
        // out. Any invalid first word moves to bins 32/33, outside profile().
        memcpy(dst, src + CSI_IQ_BYTES / 2, CSI_IQ_BYTES / 2);
        memcpy(dst + CSI_IQ_BYTES / 2, src, CSI_IQ_BYTES / 2);
    } else {
        memcpy(dst, src, CSI_IQ_BYTES);
    }
}
