#pragma once
// THE REMOTE SHUTTER of the iPhone (the app CAMERA REMOTE, app_camera.c): one HID key, VOLUME UP, which the Camera app of
// iOS takes as its shutter button (a photo; in VIDEO: start / stop). No app on the phone.
// The key goes over the iPhone link (ios_link.h): the same bond and the same connection, so the notices and the music
// go on. It is not the keyboard of BT KEYS (bt_pad.h): that one takes the radio from the iPhone link.
// The HID service is in the GATT table only while the app is open (ble_shutter.c). The app task calls these functions.
#include <stdbool.h>
#include "sdkconfig.h"

#if CONFIG_TFN_IOS_LINK
bool ble_shutter_start(void);  // the open app holds it; it stops 2 s after that app closed (false: no memory for it)
bool ble_shutter_ready(void);  // the iPhone took the key: a press goes to it
bool ble_shutter_press(void);  // press and release (false: not ready, or no free buffer)
void ble_shutter_host_ready(void);  // ble_core.c (the host task): the bonded phone learns that the service came or went
#else
static inline bool ble_shutter_start(void)
{
    return false;
}
static inline bool ble_shutter_ready(void)
{
    return false;
}
static inline bool ble_shutter_press(void)
{
    return false;
}
static inline void ble_shutter_host_ready(void)
{
}
#endif
