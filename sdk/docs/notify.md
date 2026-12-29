# Notifications, background checks, background services and secrets (thinG OS, ABI rev 5 and rev 35)

This guide is for the developer of an app file. It tells how an app sends a notification, how an app checks the
network in the background, how it runs a short service in the background (an alert that wakes the screen), and how it
keeps a token or a password. The board system is in `main/notify.h` and
`main/watch.h`. The API reference is `api.md`.

## 1. Send a notification

```c
#include "tfn/notify.h"
uint32_t id = tfn_notify("Rain at 17:20", "Light rain for about 40 minutes", "rain");
```

- The app needs the permission class `notify`. `mk_app.py` writes it into the manifest when the app calls
  `tfn_notify`. The STORE shows "SEND YOU NOTIFICATIONS" before the install.
- The notice gets the name of the app that runs now. (A watcher, section 3: the name of its app.)
- The result is 0 when the user turned the notices of the app off (SETUP > NOTIFICATIONS), or when the app sent
  10 notices in the last hour. Do not send a notice for each small change: send one for each new item.
- The text is UTF-8, English or Hebrew. The title has 71 bytes at most, the text 199, the link 63.

What the user sees:

- **The banner** drops from the top for 4 s. No banner in a game (a setting), in DO NOT DISTURB, or when the app of
  the notice is open (then the app shows the item itself).
- **The center** (the chip NOTICES of the settings panel) keeps the last 40 notices.
- **The badge** on the icon of the app counts its unread notices. It goes when the app opens.

## 2. Open the app at the item of a notice

A tap on a notice opens its app with the link as an argument. The app reads it in `enter()`:

```c
static void enter(int64_t now)
{
    const char *arg = app_launch_arg();        // "" = an open from the menu
    if (!strncmp(arg, "chan=", 5)) open_channel(arg + 5);
}
```

The argument stays until the next open of an app. Keep the link short: an id, not the content.

## 3. Check the network in the background (a watcher)

A watcher is a second, small part of the app: `watch.elf`. The board keeps it loaded, also while other apps run,
and calls its `check()` in the background rounds. A round wakes the radio and the CPU one time for all the watchers
that are due (SETUP > NOTIFICATIONS > BACKGROUND CHECKS: every 5, 10, 15 or 30 minutes, or OFF).

```c
// watch_mine.c
#include "tfn/notify.h"
#include "tfn/settings.h"
#include "tfn/watch.h"

static void check(void)
{
    // read the network (libs/tfnet), compare with the last item (store_get / store_set with the prefix of the app),
    // and send one notice for each new item
    tfn_notify("A new message", "From Dana: dinner on Friday?", "msg=812");
}

const watch_t watch_mine = {15, NULL, check};    // every_min, init, check
```

Build it with the app:

- An app of `main/apps.json`: `"watch": {"srcs": ["watch_mine.c"], "sym": "watch_mine", "every": 15}`.
- An app out of `main/`: `mk_app.py app.c --sym app_mine --name MINE --watch watch_mine.c --watch-sym watch_mine
  --watch-every 15`.

`mk_app.py` builds `watch.elf` with its own entry (`sdk/tools/host/watch_entry.c`), adds the class `background`
("CHECKS THE NETWORK IN THE BACKGROUND") and the lines `watch=`, `watch_bytes=`, `watch_sha256=` to the manifest.

The rules of a watcher:

| Rule | Why |
|---|---|
| No names of the screen, the sound or the touch (`gfx_`, `ui_`, `sfx_`, `audio_`, `input_`, `menu_`, `sysui_`, `kbd_`, `imu_` and others) | It runs while another app draws and plays. `mk_app.py` and the loader refuse them. |
| About 8 s for a check at most. 20 s is a fault, and 3 faults in a row turn the watcher off. | All watchers share one task. |
| No task of its own | The watch task runs all checks, one after the other. |
| A crash in a check turns the watcher off at the next start | The board must not crash again and again. A notice tells the user. A new version of the app turns it on again. |
| No round during a 2-board link or a game (up to 15 minutes later) | A TLS handshake takes 0.5 to 1 s of CPU. |

The app and its watcher share the saved values (`store_get` / `store_set` with the saves prefix of the app), the
files of the app and the secret store. They do not share memory: they are two loaded files.

## 4. Run a background service (an alert that cannot wait)

A round of the checks (section 3) comes each 5 to 30 minutes. Some apps must act in seconds, also while another app
runs and with the screen off: for example HOME FRONT, which shows the alerts of the Home Front Command. Such an app
asks for a **background service**: a short tick of its watcher at a period that it gives (2 s or more).

```c
// watch_mine.c (the watcher of the app: section 3)
#include "tfn/notify.h"
#include "tfn/watch.h"

static void tick(void)
{
    // a short look (a file, or one request with a short timeout); for a new event:
    tfn_notify_alert("ALERT", "The north gate", "alert",
                     TFN_NOTIFY_WAKE | TFN_NOTIFY_SOUND | TFN_NOTIFY_OPEN);
}

static void init(void)
{
    watch_service(3000, tick);  // a tick each 3 s
}

static void check(void)
{
}

const watch_t watch_mine = {60, init, check};
```

`tfn_notify_alert()` posts a notice (as `tfn_notify()`) and asks for more with its flags:

| Flag | What the board does |
|---|---|
| `TFN_NOTIFY_WAKE` | The screen comes on (also from off), and a board with a motor vibrates (SETUP > VIBRATION). |
| `TFN_NOTIFY_SOUND` | The alert sound of the system plays, also with the sound off. |
| `TFN_NOTIFY_CALM` | (rev 44) A calm notice: in DO NOT DISTURB it only goes into the list, but with `TFN_NOTIFY_OPEN` (somebody waits for an answer) the app still opens, with no sound. It never opens the app over a game. |
| `TFN_NOTIFY_OPEN` | The app opens with the link as its argument (`app_launch_arg()`). Only from the watcher or its service; nothing when the app is open already. |

`tfn_notify_end(id, after_ms)` (rev 45) takes a notice of the app out of the list by itself when its matter is closed,
for example 10 s after a question got its answer. `id` is the result of `tfn_notify()` or `tfn_notify_alert()`.

The app then shows the event and plays its own sound (HOME FRONT: the red screen and the siren). When the app is
open, it can watch by itself (its `update()`), and the service and the app must not act two times for one event:
share a key of the store for the last event (HOME FRONT: `oref_seen`).

The permission classes (`mk_app.py` adds them; the STORE shows them before the install): `service` ("RUNS A SERVICE
IN THE BACKGROUND (ALSO WITH THE SCREEN OFF)") for `watch_service()`, `sound.alert` ("PLAYS AN ALARM ALSO WHEN THE
SOUND IS OFF") for `tfn_notify_alert()`, and `background` for the watcher.

The rules of a service:

| Rule | Why |
|---|---|
| `WATCH_SVC_MAX` (2) services on a board. A third one gets `false`. | Each service keeps the WiFi on and uses the CPU. |
| The period is `WATCH_SVC_MIN_MS` (2 s) or more. | The CPU and the battery. |
| A tick has `WATCH_SVC_BUDGET_MS` (5 s) at most. `WATCH_SVC_FAULTS` (5) slow ticks in a row stop the service until a new version of the app (a notice tells the user). Give each request a short timeout. | All watchers share one task. |
| A crash in a tick turns the watcher off at the next start (as a check). | The board must not crash again and again. |
| The tick has the rules of a check: no screen, no sound, no touch, no task of its own. | It runs while another app draws and plays. |
| The user can stop the service: SETUP > NOTIFICATIONS, the row "<APP> SERVICE" (RUNS / STOPPED). The notices of the app at LIST ONLY or OFF stop the wake, the sound and the open. | The user decides. |
| A running service keeps the WiFi on (no DEEP IDLE) and the board from the automatic POWER OFF. | The battery: tell it in the text of the store. |

`watch_service_state()` (the app or its watcher) gives `WATCH_SVC_RUNS`, `WATCH_SVC_USER_OFF`, `WATCH_SVC_FAULT` or
`WATCH_SVC_NONE`: the app can tell the user when the service does not run (HOME FRONT: "ALERTS ONLY WHILE THIS APP IS
OPEN"). The service ticks run on the watch task (core 1, a low priority); a round of the checks lets a due tick run
between two checks. The console `watch` lists the services (`services`: the period, the runs, the last and the longest
tick, the faults).

A test with no network: let the tick read a file in place of the network (HOME FRONT: the line `url file:<path>` of
its settings file). The simulator runs the watchers of its apps and their services (`simulator/src/sim_watch.c`), and
`python simulator/test_service.py` sends a fake alert while another app is open and while the screen is off.

### 4.1 Answer web requests (an MCP server, a hook)

The watcher of an app can also answer web requests on the network of the board, at `http://<board>/x/<id of the app>`
(`tfn/web.h`, ABI rev 44, the class `web.serve`: "ANSWERS REQUESTS FROM YOUR NETWORK (WITH A KEY)"). It is a service with
no tick: it sleeps until a request comes. PING (`apps_gos/ping`) is the example.

```c
#include "tfn/watch.h"
#include "tfn/web.h"

static void request(const tfn_web_req_t *r)
{
    if (r->event == TFN_WEB_REQUEST) {  // r->verb, r->path, r->body, r->len
        tfn_web_answer(r->id, 200, "text/plain", "HELLO");
    }
}

static void init(void)
{
    tfn_web_serve("mcp", request);  // "mcp": the page /apps of the board shows how to connect an agent
}

static void check(void)  // (a watcher must have it)
{
}

const watch_t watch_mine = {60, init, check};
```

- **The key:** the board makes a key for each app and checks it before the app sees the request (`Authorization: Bearer
  <key>`; a wrong one gets 401). `tfn_web_key()` gives it to the app for its screen, `tfn_web_key_new()` makes another.
  A request from a page of another site gets 403.
- **An answer that comes later:** `tfn_web_hold(id, ms)` in the `TFN_WEB_REQUEST` event keeps the request open. The app
  or the watcher calls `tfn_web_wake(id)` when the answer is there: the watcher gets `TFN_WEB_WAKE` and calls
  `tfn_web_answer()`. It gets `TFN_WEB_TIME` when the time is over, and `TFN_WEB_GONE` when the client left. A held
  request answers as an event stream (one `data:` message), so its status is always 200.
- **The app and its watcher** are two files with their own variables. `tfn_shared(n)` gives both the same block of
  memory (32 KB at most, zero at first). It stays until the board restarts or the app gets a new version.
- **The limits:** `TFN_WEB_MAX` (4) open requests, a body of `TFN_WEB_BODY` (4 KB), 5 s for one call of the function
  (as a tick), and one of the 2 services of the board.

`python simulator/test_web.py` sends requests to PING with no network.

## 5. Keep a token or a password (the secret store)

```c
#include "tfn/watch.h"
tfn_secret_set("token", tok);               // the app, after the login
char tok[200];
if (tfn_secret_get("token", tok, sizeof tok) > 0) { ... }    // the app or its watcher
tfn_secret_set("token", NULL);              // the log out
```

- The class `secret` ("KEEPS A SECRET KEY ON THE BOARD").
- Each app reads only its own values. The console `storeall` does not show them.
- 400 bytes a value at most.
- The board has no flash encryption: a person with the board and a USB cable can read the flash. Keep only what the
  user can revoke (an app password, a token), and tell the user where to revoke it.

## 6. Test on a board

- `notify <app>|<title>|<text>[|<link>|<button 1>|<button 2>|<button 3>]` on the USB console posts a notice;
  `notify list` lists them; `notify clear` removes them.
- `watch` lists the loaded watchers (the time of the last check, its length, the faults); `watch now` runs a round
  now with all of them.
- `sdk/examples/watchdemo` (WATCH DEMO) is an app with a watcher and a secret.
