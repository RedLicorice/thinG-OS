#pragma once
// THE UPDATER (CONFIG_TFN_UPDATER): the board asks an update server for a new firmware and installs it (SETUP > UPDATES,
// updater_page.c; /api/update for a computer). The install is the one of ota.c: the other app slot, the check of the
// signature, the restart, the rollback when the new firmware does not run. It works only in a build that refuses an
// unsigned firmware (ota_enforced()), so the server and the way to it need no trust: plain http is enough.
// The server: "python tfn.py publish <kind>" puts a build into a folder, any static web server gives it (docs/updates.md).
#include <stdbool.h>
#include <stdint.h>
#include "updater_core.h"

typedef enum {
    UPD_IDLE,      // no check since the start
    UPD_CHECKING,  // it asks the server
    UPD_LATEST,    // the board has the newest firmware
    UPD_READY,     // a newer firmware is on the server
    UPD_LOADING,   // the install runs (its panel: ota_overlay)
    UPD_FAILED     // the last check or install failed (msg)
} upd_state_t;

typedef struct {
    upd_state_t state;
    upd_info_t info;     // UPD_READY: the new firmware
    int64_t checked_at;  // the time of the last answer of the server (epoch s; 0 = none)
    char msg[48];        // UPD_FAILED: the reason
    int done;            // UPD_LOADING: the bytes that the install took
    bool can;            // this build can install updates (it checks signatures, it has an address)
} upd_status_t;

#if CONFIG_TFN_UPDATER
void updater_init(void);  // main.c, after the notices and the WiFi: the notice of a done update, the timers
void updater_status(upd_status_t *out);
void updater_check(void);  // ask the server now (the app task)
// install the firmware that is ready; false = not now (why: the battery, no new firmware, no network)
bool updater_install(const char **why);

// The settings (saved)
bool updater_auto(void);  // CHECK: once a day by itself (the default)
void updater_set_auto(bool on);
bool updater_night(void);  // INSTALL: at night, on the charger, with the screen off (else the user installs it)
void updater_set_night(bool on);
void updater_url(char out[UPD_URL]);     // the address of the server
bool updater_set_url(const char *urls);  // "" = the address of the build; false = not an address

// The firmware in the other slot (the one before the last update); false = none that can start
bool updater_back_ver(char ver[UPD_VER]);
void updater_ver_text(const char *ver, char *out, size_t n);  // "23 DEC 04:58" (local time) or the version
bool updater_go_back(void);  // start it (a restart); the firmware of now is not offered again by itself

void updater_web(void *h);  // web_server.c: /api/update
#else
static inline void updater_init(void)
{
}
#endif
