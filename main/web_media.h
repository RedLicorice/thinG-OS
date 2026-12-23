#pragma once
// THE WEB SOCKET /ws/media: a device (a computer, sdk/tools/media_agent.py) tells the board what it plays and takes the
// keys of NOW PLAYING. The messages: media_hub.h. The web password guards it as each other route.
#include "esp_http_server.h"

void web_media_register(httpd_handle_t server);
