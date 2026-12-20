#pragma once

#include <stdbool.h>
#include <stdint.h>

// A scan of the Bluetooth LE devices nearby (the NimBLE observer role): their names and their signal (RSSI). An app
// starts the scan, then reads the list of the devices that it heard (ble_scan_get) in each frame. The BLE stack
// starts with the scan when it is not on; the scan stops at ble_scan_stop(), or about 2 s after the app that started it
// closes (and the stack with it when nothing else uses it). The scan runs beside the BLE gamepad of BT KEYS (bt_pad.h)
// and the iPhone link: one stack for all.

#define BLE_SCAN_MAX  16  // the devices in the list (a new one takes the place of the one heard the longest time ago)
#define BLE_SCAN_NAME 20  // the bytes of a name with its end 0

typedef struct {
    uint8_t addr[6];           // the address of the device
    char name[BLE_SCAN_NAME];  // the name of its advertising (UTF-8), "" = none heard yet
    int8_t rssi;               // the signal of its last packet in dBm (-100 .. -20 or so)
    int64_t seen_ms;           // the time of its last packet (esp_timer, ms)
    uint32_t packets;          // the packets heard from it since the start of the scan
} ble_seen_t;

// Start the scan. name_prefix: keep only the devices with a name that starts with it (NULL or "": all). The list
// starts empty. false = no Bluetooth on this board, or too little internal RAM for the start of the stack.
bool ble_scan_start(const char *name_prefix);
// Stop the scan (and the BLE stack when nothing else uses it: its internal RAM comes back).
void ble_scan_stop(void);
// The scan runs.
bool ble_scan_on(void);
// Copy the list (at most max devices) into out: returns the number of devices.
int ble_scan_get(ble_seen_t *out, int max);
