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

// THE RAW REPORTS (ABI rev 39): each advertising packet and scan response that the scan hears, with no name filter and
// no merge of the packets of one device (a tracker radar reads the bytes of each packet). The stack puts each report
// into a queue (128 reports; when it is full, the oldest report goes and the drop counts); the app task takes the
// queue at its next frame and calls the callback of the app before its update(), one call for each report. The app
// never runs in the task of the stack. While a callback is set the scan is passive (no scan request: the air stays
// free for the links of the board, and a tracker does not see the board); the list of ble_scan_get() works as before.
// The callback goes at ble_scan_on_adv(NULL) and when the app closes. Start the scan with ble_scan_start() as before.
#define BLE_ADV_DATA 31  // the bytes of a legacy advertising packet

typedef struct {
    uint8_t addr[6];             // the address of the device (the order of the packet: addr[5] is the first byte)
    uint8_t addr_type;           // 0 = public, 1 = random (a tracker: random, it changes over time)
    int8_t rssi;                 // the signal of this packet in dBm
    uint8_t scan_rsp;            // 1 = a scan response, 0 = an advertising packet
    uint8_t len;                 // the bytes of data
    uint8_t data[BLE_ADV_DATA];  // the advertising data (AD structures: length, type, value)
    int64_t t_ms;                // the time of the packet (esp_timer, ms)
} ble_adv_t;

// Set the callback of the raw reports (NULL: off; the queue is emptied). false = no Bluetooth on this board, or no
// memory for the queue (PSRAM).
bool ble_scan_on_adv(void (*cb)(const ble_adv_t *a));
