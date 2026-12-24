// The internet of the board (net.h): the WiFi with an address, or the default route over BLE NET (ble_net.c).
#include "net.h"
#include "app.h"
#include "ble_net.h"
#include "esp_log.h"
#include "wifi.h"

#define FN_MAX 4
static void (*s_fn[FN_MAX])(bool online);  // (the app task)
static bool s_told;

bool net_online(void)
{
    return wifi_state() == WIFI_CONNECTED || ble_net_routed();
}

void net_on_change(void (*fn)(bool online))
{
    for (int i = 0; i < FN_MAX; i++) {
        if (!s_fn[i]) {
            s_fn[i] = fn;
            return;
        }
    }
    ESP_LOGE("net", "no room for one more listener");
}

static void tell(void)  // (the app task)
{
    const bool on = net_online();
    if (on == s_told) {
        return;
    }
    s_told = on;
    ESP_LOGI("net", "%s", !on ? "offline" : wifi_state() == WIFI_CONNECTED ? "online: WiFi" : "online: the iPhone app");
    for (int i = 0; i < FN_MAX && s_fn[i]; i++) {
        s_fn[i](on);
    }
}

void net_changed(void)
{
    if (net_online() != s_told) {
        app_task_call(tell);
    }
}
