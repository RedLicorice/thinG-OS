#pragma once
// A web socket handler (web_walkie.c, web_media.c) receives its message with this.
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_http_server.h"

// Receives the whole frame into f (at most max bytes). f->payload is a new buffer in the PSRAM with a 0 after its end:
// free() it. An error or a longer frame gives an error and no buffer (return it: the socket closes).
static inline esp_err_t web_ws_recv(httpd_req_t *req, httpd_ws_frame_t *f, size_t max)
{
    memset(f, 0, sizeof *f);
    esp_err_t e = httpd_ws_recv_frame(req, f, 0);  // (its type and its length)
    if (e != ESP_OK || f->len > max) {
        return e != ESP_OK ? e : ESP_FAIL;
    }
    f->payload = heap_caps_calloc(1, f->len + 1, MALLOC_CAP_SPIRAM);
    if (!f->payload) {
        return ESP_ERR_NO_MEM;
    }
    e = f->len ? httpd_ws_recv_frame(req, f, f->len) : ESP_OK;
    if (e != ESP_OK) {
        free(f->payload);
        f->payload = NULL;
    }
    return e;
}
