// The simulator: /data is a folder of the PC, so there are no sectors: no size, and each read fails.
#pragma once
#include <stddef.h>
#include "esp_err.h"
#include "esp_vfs_fat.h"

static inline size_t wl_sector_size(wl_handle_t h)
{
    (void)h;
    return 1;
}
static inline size_t wl_size(wl_handle_t h)
{
    (void)h;
    return 0;
}
static inline esp_err_t wl_read(wl_handle_t h, size_t at, void *to, size_t n)
{
    (void)h, (void)at, (void)to, (void)n;
    return ESP_FAIL;
}
static inline esp_err_t wl_write(wl_handle_t h, size_t at, const void *from, size_t n)
{
    (void)h, (void)at, (void)from, (void)n;
    return ESP_FAIL;
}
static inline esp_err_t wl_erase_range(wl_handle_t h, size_t at, size_t n)
{
    (void)h, (void)at, (void)n;
    return ESP_FAIL;
}
