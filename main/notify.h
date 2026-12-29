#pragma once
// The OS part of this header: the public part (the API of the apps) is in tfn/notify.h.
#include "tfn/notify.h"

#include <stdbool.h>
#include <stdint.h>
#include "app.h"
#include "input.h"
#include "kfont.h"

#define NT_MAX    40  // the notices that the board keeps (a new one pushes out the oldest)
#define NT_NAME   20  // the menu name of the app
#define NT_TITLE  72
#define NT_TEXT   200
#define NT_LINK   64
#define NT_ACT    20
#define NT_NACT   3         // the buttons of a notice
#define NT_SYSTEM "SYSTEM"  // the app name of the notices of the firmware and the manager

typedef struct {
    uint32_t id;           // > 0, one number for each notice of this board
    uint32_t t;            // the time of the notice (epoch seconds; 0 = the board did not know the time)
    char app[NT_NAME];     // the menu name of the app that it opens (NT_SYSTEM: the notice opens the center)
    char title[NT_TITLE];  // UTF-8 (English or Hebrew)
    char text[NT_TEXT];
    char link[NT_LINK];         // the argument for the app (app_launch_arg()); "" = the app opens as it is
    char act[NT_NACT][NT_ACT];  // the buttons ("" = none)
    char cb[NT_LINK];           // the manager reads the answer of a button with this key ("" = no answer)
    uint8_t read;               // 1 = seen (no badge, no banner)
    uint8_t ends;               // 1 = it goes by itself (notify_end): it does not come back after a restart
} notice_t;

void notify_init(void);  // main.c, after the storage and the settings: the notices of the file

// A new notice (any task). Returns its id, or 0 when the notices of this app are off (SETUP > NOTIFICATIONS), all
// notices are off, or the app sent more than NT_RATE notices in the last hour.
uint32_t notify_post(const char *app, const char *title, const char *text, const char *link);
// The same with up to three buttons (act: NULL or "" = none) and the key of the answer for the manager.
uint32_t notify_post_ex(const char *app, const char *title, const char *text, const char *link,
                        const char *const act[NT_NACT], const char *cb);
// The same with options: NT_OPT_QUIET = into the list and the badge only (no banner, no wake, no voice: a notice that
// is old or silent on the phone); NT_OPT_NO_RATE = no limit of NT_RATE in an hour (the notices of a phone, ios_link.c).
#define NT_OPT_QUIET   0x1u
#define NT_OPT_NO_RATE 0x2u
uint32_t notify_post_opt(const char *app, const char *title, const char *text, const char *link,
                         const char *const act[NT_NACT], const char *cb, unsigned opt);

int notify_count(void);                 // the notices that the board keeps
int notify_unread(const char *app);     // the unread notices of an app (NULL: of all apps): the badge
bool notify_get(int i, notice_t *out);  // a copy of the notice i (0 = the newest)
void notify_remove(uint32_t id);
// A notice whose matter is closed goes by itself after after_ms (0 = now); a second call can only make it shorter.
void notify_end(uint32_t id, uint32_t after_ms);
void notify_end_link(const char *app, const char *link, uint32_t after_ms);  // all notices of an app with this link
void notify_clear(void);
void notify_seen_app(const char *app);  // the app opened: its notices are read (main.c)
// The answers of the buttons for the manager (web_sys.c, GET /api/notify): JSON; clear = they go after this read.
int notify_json(char *out, int max, bool clear_answers);

// The settings of an app (the store key "na_<crc32 of the name>"); and the switches of all notices.
enum {
    NM_ON,
    NM_LIST,
    NM_OFF
};  // ON = banner, list, badge; LIST = list and badge; OFF = nothing
int notify_mode(const char *app);
void notify_set_mode(const char *app, int m);
bool notify_wake(const char *app);
void notify_set_wake(const char *app, bool on);
bool notify_sound(const char *app);
void notify_set_sound(const char *app, bool on);
bool notify_ping(void);  // the ping of the notices (the drawer); an alert of an app keeps its own sound
void notify_set_ping(bool on);
void notify_read_all(void);
bool notify_all_on(void);
void notify_set_all(bool on);
int notify_dnd(void);  // 0 = 23:00-07:00 (the default), 1 = 22:00-08:00, 2 = OFF
void notify_set_dnd(int v);
bool notify_in_games(void);  // true = a banner also in a game
void notify_set_in_games(bool on);
int notify_apps(char names[][NT_NAME], int max);  // the apps that sent notices (the SETUP page)

// CONFIG_TFN_NOTIFY_FILTER: THE FILTER OF THE IPHONE NOTICES (notify_apps.inc, notify_filter_core.h): the apps of the phone by bundle id, each
// ON, LIST (no banner, sound or wake) or OFF; and the DO NOT DISTURB window (it replaces the presets of notify_dnd).
#include "notify_filter_core.h"
// ios_link.c: a notice of the app id (name: from the phone, NULL = not known; count: a new notice, not a change).
// Returns NF_ON, NF_LIST or NF_OFF.
int notify_app_seen(const char *id, const char *name, bool count);
bool notify_app_name(const char *id, char *out, int n);  // the name that the list keeps for id
bool notify_app_set(const char *id, int f);              // false = a bad id or filter
bool notify_app_remove(const char *id);                  // out of the list (its filter too); false = a bad id
int notify_phone_apps(nf_app_t *out);                    // a copy (NF_MAX), the most recently used first; the count
int notify_apps_json(char *o, int max);                  // [{"id","name","n","last","f"}, ...]
void notify_dnd_get(nf_dnd_t *w);
void notify_dnd_set(const nf_dnd_t *w);
int notify_dnd_json(char *o, int max);  // {"on":true,"from":1320,"to":420}

// main.c: the app task.
void notify_tick(int64_t now);  // the banner, the sound, the file
void notify_alert_tick(
        int64_t now);  // the wake, the sound and the open of an alert (each pass, also with the screen off)
bool notify_input(const input_event_t *ev);  // true = the banner or the center took the touch
void notify_draw(int64_t now);               // the banner over the frame of the app, or the whole center
bool notify_center_on(void);                 // the center shows (the app stops under it)
void notify_center_open(void);
void notify_center_close(void);
// BACK in the center: from the page of a notice to the list, from the list to the watch face or the app
void notify_center_back(void);
// draw the center as it shows after notify_center_open() (a slide of the watch face), with no notice read
void notify_center_paint(void);
void notify_answer(const notice_t *n, int button);  // a button of a notice: the answer to the phone or the manager
void notify_age(uint32_t t, char out[12]);          // the age of a notice: "NOW", "5 MIN" ("" = not known)
// one line of s that fits w px (a cut ends with "..."), its line breaks as spaces
void notify_fit(const kfont_t *f, const char *s, int w, char *out, int n);
bool notify_banner_on(void);  // a banner shows (no pull of the panel on it)
bool notify_game_now(void);   // a game shows now (the background rounds wait: watch.h)
