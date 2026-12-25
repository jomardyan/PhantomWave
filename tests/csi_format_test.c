#include "csi_format.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    const uint32_t wide = 1u << 7;
    const uint32_t stbc = 1u << 28;
    assert(csi_ht20_valid(0, 128));
    assert(csi_ht20_valid(stbc, 256));
    assert(!csi_ht20_valid(0, 127));
    assert(!csi_ht20_valid(0, 256));
    assert(!csi_ht20_valid(stbc, 128));
    assert(!csi_ht20_valid(stbc, 255));
    assert(!csi_ht20_valid(wide, 256));
    assert(!csi_ht20_valid(wide | stbc, 256));
    assert(!csi_ht20_valid(wide, 128));

    // Encode the signed carrier index in I and its negative in Q. Set a
    // sentinel for every byte in the extra STBC field to expose stray reads.
    int8_t ht[256], legacy[128], actual[128];
    memset(ht, 99, sizeof(ht));
    for (int k = -32; k <= 31; k++) {
        int f = 2 * (32 + k);
        int d = 2 * (k < 0 ? k + 64 : k);
        ht[f] = legacy[d] = k;
        ht[f + 1] = legacy[d + 1] = -k;
    }
    csi_copy_iq(actual, ht, true);
    assert(memcmp(legacy, actual, sizeof(actual)) == 0);
    memset(actual, 0, sizeof(actual));
    csi_copy_iq(actual, legacy, false);
    assert(memcmp(legacy, actual, sizeof(actual)) == 0);

    // Neither radio's unreliable first word may reach a sensing band.
    for (int centered = 0; centered <= 1; ++centered) {
        int8_t *input = centered ? ht : legacy;
        memset(input, 99, 4);
        csi_copy_iq(actual, input, centered);
        for (int k = 2; k <= 25; ++k) {
            assert(actual[2 * k] == k && actual[2 * k + 1] == -k);
            assert(actual[2 * (64 - k)] == -k && actual[2 * (64 - k) + 1] == k);
        }
    }
    puts("CSI format tests passed");
    return 0;
}
