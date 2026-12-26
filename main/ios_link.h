#pragma once
// THE IPHONE LINK (CONFIG_TFN_IOS_LINK): the board pairs with an iPhone with no app on the phone, and uses the
// services that iOS gives to each bonded Bluetooth LE accessory:
// - ANCS: the notices of the phone go to the notices of the board; a notice that goes from the phone
//   goes from the board; the actions of a notice (ANSWER / DECLINE of a call) are its buttons;
// - AMS: the music that plays on the phone, and its keys (play / pause, next, previous, volume);
// - CTS: the time of the phone sets the clock of the board when it has no network time.
// The link runs in the background (each app, the screen off) while SETUP > IPHONE is ON (store "ios_on"). The board
// stays a peripheral: it advertises, the phone connects, the board asks for a bond and reads the services as a GATT
// client. With the option off, the functions below are empty and nothing of the link is in the build.
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "sdkconfig.h"
#include "ios_proto.h"

// the state of the link (ios_link_status)
enum {
    IOS_OFF,      // SETUP > IPHONE is OFF (or no Bluetooth)
    IOS_FAILED,   // the stack did not start (not enough internal RAM): the board tries again
    IOS_WAITING,  // the board advertises: it waits for the iPhone (a new pairing or the bonded phone)
    IOS_PAUSED,   // an app has the radio as a gamepad, a keyboard or BLE-MIDI: the iPhone waits
    IOS_LINKING,  // connected: the bond, the services
    IOS_READY,    // connected and the services read
};

typedef struct {
    int state;            // IOS_*
    char peer[32];        // the name of the iPhone ("" = not known)
    char name[32];        // the name of the board in the list of the iPhone
    bool paired;          // the board keeps a bond with an iPhone
    bool pairing;         // the pairing window is open: a new iPhone can pair now (ios_link.c THE CENTRALS)
    bool ancs, ams, cts;  // the services that the phone gave
    uint32_t notices;     // the notices that came since the start
} ios_status_t;

#if CONFIG_TFN_IOS_LINK
void ios_link_init(void);     // main.c, at the start of the board: the link starts (after BLE_BOOT_MS) when it is ON
bool ios_link_enabled(void);  // SETUP > IPHONE (default: CONFIG_TFN_IOS_LINK_DEFAULT)
void ios_link_set_enabled(bool on);  // (the app task: the link starts or stops now)
void ios_link_pair(void);            // SETUP > PAIR IPHONE: a new iPhone can pair for 2 minutes
void ios_link_forget(void);          // SETUP > FORGET IPHONE: the bond goes (the phone must forget the board too)
void ios_link_status(ios_status_t *out);
// the music that plays now (false: no AMS); a key of MEDIA_*
bool ios_link_media(media_now_t *out);
void ios_link_media_cmd(int cmd);
// the drawer: its keys show, so they need a fast link (more power)
void ios_link_fast(bool on);
// power.c (CONFIG_TFN_IOS_REST_ON_BATTERY): true = the link is off, its setting and its bond stay; false = it starts again
void ios_link_rest(bool on);
// notify.c: the answer of a button of a notice; true = it was a notice of the iPhone (the action goes to the phone)
bool ios_link_answer(const char *cb, int button);
// bt_pad.c (the forget of GAMEPAD): true = this address (6 bytes, NimBLE order) is the bonded iPhone, whose bond stays
bool ios_link_is_peer(const uint8_t val[6]);
// ble_net.c (the host task): the need of BLE NET for a short interval changed. true = conn is the iPhone link, which
// asks for the interval now (or when its setup ends); false = another central
bool ios_link_speed_update(uint16_t conn);
#else
static inline bool ios_link_speed_update(uint16_t conn)
{
    (void)conn;
    return false;
}
static inline bool ios_link_is_peer(const uint8_t val[6])
{
    (void)val;
    return false;
}
static inline void ios_link_init(void)
{
}
static inline bool ios_link_enabled(void)
{
    return false;
}
static inline void ios_link_set_enabled(bool on)
{
    (void)on;
}
static inline void ios_link_pair(void)
{
}
static inline void ios_link_forget(void)
{
}
static inline void ios_link_fast(bool on)
{
    (void)on;
}
static inline void ios_link_rest(bool on)
{
    (void)on;
}
static inline void ios_link_status(ios_status_t *out)
{
    *out = (ios_status_t){.state = IOS_OFF};
}
static inline bool ios_link_media(media_now_t *out)
{
    memset(out, 0, sizeof *out);
    out->state = out->volume = -1;
    return false;
}
static inline void ios_link_media_cmd(int cmd)
{
    (void)cmd;
}
static inline bool ios_link_answer(const char *cb, int button)
{
    (void)cb;
    (void)button;
    return false;
}
#endif
