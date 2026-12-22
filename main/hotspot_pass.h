#pragma once
// The key of the WPA2 hotspot of the route /api/hotspot (CONFIG_TFN_HOTSPOT_ROUTE, wifi.c): 16 characters from 32
// that a person cannot mix up (no 0, 1, l, o), so each random byte gives 5 bits with no bias: 80 bits. No ESP-IDF
// here: the host test is tests/unit/test_notify_filter.c.
#include <stdint.h>

#define HS_PASS_LEN 16
#define HS_ALPHABET "abcdefghijkmnpqrstuvwxyz23456789"  // (32 characters)

// out: HS_PASS_LEN + 1 bytes; rnd: HS_PASS_LEN random bytes (esp_fill_random)
static inline void hs_pass_make(char *out, const uint8_t *rnd)
{
    for (int i = 0; i < HS_PASS_LEN; i++) {
        out[i] = HS_ALPHABET[rnd[i] & 31];
    }
    out[HS_PASS_LEN] = 0;
}
