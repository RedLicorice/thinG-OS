#pragma once
// The OS part of this header: the public part (the API of the apps) is in tfn/bt_pad.h.
#include "tfn/bt_pad.h"

#include <stdbool.h>
#include <stdint.h>

// The board as a Bluetooth LE gamepad (HID over GATT). Windows, Android, macOS and
// Linux see a standard game controller: 16 buttons, a hat switch (8 directions) and
// 4 axes (X, Y = the left stick, Z, Rz = the right stick). The same device is also a
// keyboard (with its LEDs), the media keys and a mouse with a wheel (BT KEYS).
// The gamepad starts at bt_pad_start() (the BLE stack starts with it, or starts again with the services of the gamepad
// in its table). It stops about 2 s after the app that started it closes; the stack stops too when nothing else uses
// it (it keeps about 35-42 KB of internal RAM, and with it on, the SD card reads and the WiFi can fail). A paired
// computer reconnects when the app opens again. Pairing: "just works", bonds are kept in NVS.

// Stop the stack and give its RAM back (from the app task); the next bt_pad_start() starts it again.
void bt_pad_stop(void);
// Each frame of the app task: the stop after the app that holds the stack closed.
void bt_pad_tick(int64_t now_ms);

#define BT_MOD_RCTRL  0x10
#define BT_MOD_RSHIFT 0x20
#define BT_MOD_RALT   0x40
#define BT_MOD_RGUI   0x80

// The same stack also holds the BLE-MIDI service (ble_midi.c). on = advertise the MIDI
// service with the MIDI name (the MIDI app is open); off = advertise the gamepad (the
// default). A connection that is up stays up.
void bt_pad_adv_midi(bool on);
const char *bt_pad_midi_name(void);  // "TFN MIDI"
