// The web socket of the media devices (see web_media.h). The web task receives; a key goes out through the work queue
// of the web server, so the app task never waits for the network.
#include "web_media.h"
#include <stdlib.h>
#include <string.h>
#include "esp_log.h"
#include "lwip/sockets.h"
#include "media_hub.h"
#include "tfn_util.h"
#include "web_ws.h"

#define MSG_MAX 1024

typedef struct {
    int fd;
    char text[48];
} out_t;

static httpd_handle_t s_hd;

static bool alive(int fd)
{
    return httpd_ws_get_fd_info(s_hd, fd) == HTTPD_WS_CLIENT_WEBSOCKET;
}
static void send_work(void *arg)
{
    out_t *o = arg;
    httpd_ws_frame_t f = {.type = HTTPD_WS_TYPE_TEXT, .payload = (uint8_t *)o->text, .len = strlen(o->text)};
    if (!alive(o->fd) || httpd_ws_send_frame_async(s_hd, o->fd, &f) != ESP_OK) {
        media_dev_gone(o->fd);
    }
    free(o);
}
static void send_text(int fd, const char *text)
{
    out_t *o = malloc(sizeof *o);
    if (!o) {
        return;
    }
    o->fd = fd;
    strlcpy(o->text, text, sizeof o->text);
    if (httpd_queue_work(s_hd, send_work, o) != ESP_OK) {
        free(o);
    }
}

// a device that went away with no word (a computer that sleeps) closes after 45 s
static void watch_socket(int fd)
{
    const int on = 1, idle = 30, step = 5, count = 3;
    setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof on);
    setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof idle);
    setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &step, sizeof step);
    setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &count, sizeof count);
}

static esp_err_t ws_media(httpd_req_t *req)
{
    const int fd = httpd_req_to_sockfd(req);
    if (req->method == HTTP_GET) {
        watch_socket(fd);
        return ESP_OK;  // (the handshake)
    }
    httpd_ws_frame_t f;
    const esp_err_t e = web_ws_recv(req, &f, MSG_MAX);
    if (e != ESP_OK) {
        media_dev_gone(fd);
        return e;
    }
    if (f.type == HTTPD_WS_TYPE_CLOSE) {
        media_dev_gone(fd);
    } else if (f.type == HTTPD_WS_TYPE_TEXT && !media_dev_msg(fd, (const char *)f.payload, (int)f.len, tfn_now_ms())) {
        ESP_LOGW("media", "the message of the device on socket %d is not good", fd);
    }
    free(f.payload);
    return ESP_OK;
}

void web_media_register(httpd_handle_t server)
{
    s_hd = server;
    media_dev_link(send_text, alive);
    const httpd_uri_t u = {.uri = "/ws/media", .method = HTTP_GET, .handler = ws_media, .is_websocket = true};
    httpd_register_uri_handler(server, &u);
}
