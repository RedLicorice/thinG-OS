#pragma once

#include <stdbool.h>
#include <stdint.h>

// WiFi station, started on demand. When it is connected, a small web server
// lists the files in /data (exports, samples) for download in a browser.

typedef enum {
    WIFI_OFF,
    WIFI_IDLE,
    WIFI_CONNECTING,
    WIFI_CONNECTED,
    WIFI_FAILED
} wifi_state_t;

wifi_state_t wifi_state(void);
const char *wifi_ip(void);  // "" if not connected

const char *wifi_hotspot_ssid(void);  // for example "G-OS-2F95"

// The address of the web page for the screens: the WiFi address, else the hotspot
// address, else NULL (no web page now).
const char *wifi_web_ip(void);

// THE ACCESS POINT SCAN OF AN APP (ABI rev 40, the permission wifi.scan), as an event: no task and no poll in the app.
// The firmware starts one short scan of the 2.4 GHz channels after_ms ms from now (a one-shot timer): active, at most
// 120 ms on each channel, back on the channel of the router between two channels, so the connection of the board and
// its web server keep working (about 2.3 s for the 13 channels). At the end of the scan the firmware calls cb on the app task (before update()) with each
// access point heard (one record for each BSSID, the hidden ones too), at most WIFI_APS_MAX, in the order of the
// driver. n = -1: no scan was possible now (the WiFi is off or connects, the board scans for itself, a capture runs):
// call again later. The records are valid until cb returns. To scan again, call wifi_scan_aps() again (also from cb).
// A new call replaces the call that waits; cb NULL stops (a scan that runs ends unseen). The callback goes when the app
// closes. false = no WiFi in this firmware (cb is never called).
#define WIFI_APS_MAX 32
typedef struct {
    uint8_t bssid[6];  // the address of the access point (the key: one network can have many)
    char ssid[33];     // the name of the network, "" = a hidden network
    int8_t rssi;       // the signal in dBm
    uint8_t ch;        // the channel (1 .. 14)
    uint8_t auth;      // the security (wifi_auth_mode_t of ESP-IDF: 0 = open)
    bool mine;         // the board is connected to this access point now
} wifi_ap_seen_t;
bool wifi_scan_aps(void (*cb)(const wifi_ap_seen_t *ap, int n), int after_ms);
