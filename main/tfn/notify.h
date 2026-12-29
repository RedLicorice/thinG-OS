#pragma once

// NOTIFICATIONS: clickable notices for the user. An app needs a permission to send one, and an option in SETUP
// turns the notices off. The system can also notify the user of a new firmware, or of an update for an app.
//
// A notice comes from the system, from the manager (POST /api/notify, web_sys.c) or from an app (tfn_notify(); a store
// app needs the permission class "notify"). The board keeps the last NT_MAX notices (PSRAM and /data/notify.bin).
// What the user sees (notify.c):
// - THE BANNER: it drops from the top for 4 s; a tap opens the app at the item of the notice (app_open_arg()), a swipe
//   up puts it away (the notice stays in the list). No banner in a game (a setting), in DO NOT DISTURB, or when the
//   app of the notice is open. With the screen off the notice waits (WAKE THE SCREEN is a choice of each app).
// - THE CENTER: all notices on one page (the chip NOTICES of the settings panel opens it): a tap opens, a swipe of a
//   row to the side removes it, CLEAR ALL (tap again), the buttons of a notice (the answer goes to the manager).
// - THE BADGE: the count of the unread notices of an app on its icon in the menu.
// - SETUP > NOTIFICATIONS: ALL ON / OFF, DO NOT DISTURB, IN GAMES, and for each app ON / LIST ONLY / OFF, WAKE, SOUND.
#include <stdbool.h>
#include <stdint.h>
#include "app.h"
#include "input.h"

// A store app (the ABI name, the permission class "notify"): a notice of the app that runs now.
uint32_t tfn_notify(const char *title, const char *text, const char *link);

// AN ALERT (the permission class "sound.alert"): a notice, and what the flags ask. The flags act only when the user
// keeps the notices of the app ON (SETUP > NOTIFICATIONS; LIST ONLY and OFF stop them), also in DO NOT DISTURB:
// - TFN_NOTIFY_WAKE: the screen comes on (also from off), and a board with a motor vibrates (SETUP > VIBRATION);
// - TFN_NOTIFY_SOUND: the alert sound of the system, also with the sound off (not when the user turns SOUND of the
//   app off);
// - TFN_NOTIFY_OPEN: the app opens with the link as its argument (app_launch_arg()); only from a watcher or its
//   service (watch.h), and not when the app is open already.
// - TFN_NOTIFY_CALM: in DO NOT DISTURB there is no sound, and TFN_NOTIFY_WAKE acts only with TFN_NOTIFY_OPEN (somebody
//   waits for an answer); no app opens over a game. The notice stays in the list.
// An app can send 30 alerts in an hour. Returns the id of the notice, or 0.
#define TFN_NOTIFY_WAKE  0x1u
#define TFN_NOTIFY_SOUND 0x2u
#define TFN_NOTIFY_OPEN  0x4u
#define TFN_NOTIFY_CALM  0x8u
uint32_t tfn_notify_alert(const char *title, const char *text, const char *link, uint32_t flags);

// THE END OF A NOTICE: its matter is closed (a question has its answer, a download is ready), so it goes from the list by
// itself after after_ms (0 = now). id = the result of tfn_notify() or tfn_notify_alert(); only a notice of the same app.
void tfn_notify_end(uint32_t id, uint32_t after_ms);
