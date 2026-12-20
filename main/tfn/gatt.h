#pragma once

#include <stdbool.h>
#include <stdint.h>

// THE OWN BLUETOOTH SERVICE OF AN APP: a phone app talks to the board app over Bluetooth LE, with no pairing.
//
// The app declares its service in app.json (sdk/docs/app_json.md), and gets the permission class "ble.gatt":
//   "gatt": {"service": "<uuid128>", "rx": "<uuid128>", "tx": "<uuid128>", "open": true}
// - rx: the phone writes to the board (write, and write without response);
// - tx: the board sends to the phone (notify);
// - "open": true = no encryption and no pairing (the board never asks a central for a bond, so a phone that only uses
//   this service sees no pairing dialog); false = the phone must pair first (an encrypted link, "just works").
//
// The board puts the service of each installed app that declares one into its GATT table, and advertises while such
// an app is installed (not only open): the UUID of the service (of the open app, else of the first app), the
// manufacturer data of tfn_gatt_adv_data (company 0xFFFF) and the name of the board. So the phone finds the board from
// the menu. The board keeps the link with an iPhone (SETUP > IPHONE) at the same time: up to 3 connections.
//
// Only the open app gets a working API (the calls of another app, or of an app with no "gatt" in its manifest, give
// false, an error or NULL). While the app is not open, a write of the phone to its rx is dropped: a write with
// response gets the ATT error 0x0E ("unlikely error"). An install or a removal of such an app changes the GATT table:
// the board restarts its Bluetooth (the links drop), and a bonded phone gets "Service Changed".

// the errors of tfn_gatt_notify (the NimBLE codes BLE_HS_*, negative)
#define TFN_GATT_E_SIZE   (-4)  // n > tfn_gatt_mtu() - 3, or n <= 0
#define TFN_GATT_E_BUSY   (-6)  // no room now (the buffers of the radio are full): try again in a few ms
#define TFN_GATT_E_NOCONN (-7)  // no central, or it did not subscribe to tx
#define TFN_GATT_E_NOAPP  (-8)  // not the open app, or it has no service

// The writes of the phone to rx: cb(data, n) runs on the task of the Bluetooth host for each write (n: 1 .. 512).
// Copy the data and return quickly (no wait, no draw). NULL: no more calls. false: no service for this app.
bool tfn_gatt_on_write(void (*cb)(const uint8_t *d, int n));
// Send n bytes to the phone (a notification of tx): 0 = sent to the radio, < 0 = TFN_GATT_E_*.
int tfn_gatt_notify(const uint8_t *d, int n);
// A central uses the service (it subscribed to tx, or wrote to rx), and is still connected.
bool tfn_gatt_connected(void);
// The ATT MTU of that link (a notification has at most MTU - 3 bytes); 0 = no central.
int tfn_gatt_mtu(void);
// The signal of that central in dBm; 127 = no central (or not known).
int8_t tfn_gatt_rssi(void);
// The manufacturer data of the advertising (company 0xFFFF): up to 10 bytes (more are cut; n 0 = none). It stays
// until the next call or the restart of the board, also after the app closes.
void tfn_gatt_adv_data(const uint8_t *d, int n);
// NULL, or why a central cannot connect now: "max connections" (all the links of the board are in use), "radio busy"
// (an app has the radio as a gamepad), "bluetooth off" (the stack did not start), "no service" (not the open app).
const char *tfn_gatt_busy(void);
