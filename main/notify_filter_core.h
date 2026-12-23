#pragma once
// The pure part of the filter of the iPhone notices and of the DO NOT DISTURB window (CONFIG_TFN_NOTIFY_FILTER,
// notify_apps.inc): the list of the apps that sent notices (LRU), the decision for a notice, the window. No ESP-IDF
// here: the host test is tests/unit/test_notify_filter.c.
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define NF_MAX  32  // the apps in the list (a new one pushes out the least recently used one)
#define NF_ID   64  // the bundle id ("com.apple.MobileSMS"; ANCS_APP_ID)
#define NF_NAME 24  // the name that the phone gives (Get App Attributes)
#define NF_DAY  1440

// the filter of an app: ON = as before (a banner, the sound, the wake); LIST = the list and the badge only; OFF = no
// notice
enum {
    NF_ON,
    NF_LIST,
    NF_OFF
};

typedef struct {
    char id[NF_ID];
    char name[NF_NAME];  // "" = not known yet
    uint32_t n;          // the notices of this app since it came into the list
    uint32_t last;       // the time of the last notice (unix s; 0 = not known)
    uint32_t use;        // the stamp of the last use (the LRU order)
    uint8_t f;           // NF_ON, NF_LIST, NF_OFF
} nf_app_t;

typedef struct {
    nf_app_t a[NF_MAX];
    int n;
    uint32_t clock;  // the last stamp
} nf_list_t;

static inline const char *nf_name_of(int f)
{
    return f == NF_LIST ? "list" : f == NF_OFF ? "off" : "on";
}
// "on", "list", "off" -> NF_*; -1 = not a filter
static inline int nf_parse(const char *s)
{
    return !strcmp(s, "on") ? NF_ON : !strcmp(s, "list") ? NF_LIST : !strcmp(s, "off") ? NF_OFF : -1;
}

// a bundle id that the list takes: 1 to NF_ID - 1 printable ASCII characters, no quote and no backslash (the JSON)
static inline bool nf_id_ok(const char *id)
{
    size_t n = id ? strlen(id) : 0;
    if (!n || n >= NF_ID) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        const unsigned char c = (unsigned char)id[i];
        if (c < 0x21 || c > 0x7E || c == '"' || c == '\\') {
            return false;
        }
    }
    return true;
}

static inline int nf_find(const nf_list_t *l, const char *id)
{
    for (int i = 0; i < l->n; i++) {
        if (!strcmp(l->a[i].id, id)) {
            return i;
        }
    }
    return -1;
}

// The place of a new app when the list is full: the least recently used app with the default filter (ON), so a choice
// of the user stays; when each app has a choice, the least recently used app.
static inline int nf_victim(const nf_list_t *l)
{
    int best = -1, any = 0;
    for (int i = 0; i < l->n; i++) {
        if (l->a[i].use < l->a[any].use) {
            any = i;
        }
        if (l->a[i].f == NF_ON && (best < 0 || l->a[i].use < l->a[best].use)) {
            best = i;
        }
    }
    return best >= 0 ? best : any;
}

// The app of id: found, or put into the list (a new app: NF_ON). Its stamp becomes the newest. -1 = not a good id.
static inline int nf_get(nf_list_t *l, const char *id)
{
    if (!nf_id_ok(id)) {
        return -1;
    }
    int i = nf_find(l, id);
    if (i < 0) {
        i = l->n < NF_MAX ? l->n++ : nf_victim(l);
        memset(&l->a[i], 0, sizeof l->a[i]);
        memcpy(l->a[i].id, id, strlen(id) + 1);
    }
    l->a[i].use = ++l->clock;
    return i;
}

// A notice of the app id: the name (NULL or "" = no change), the count (count: a new notice, not a change of one) and
// the time now (unix s, 0 = not known). Returns the filter of the app (NF_ON for an id that the list does not take).
static inline int nf_seen(nf_list_t *l, const char *id, const char *name, bool count, uint32_t now)
{
    const int i = nf_get(l, id);
    if (i < 0) {
        return NF_ON;
    }
    nf_app_t *a = &l->a[i];
    if (name && name[0]) {
        size_t k = strlen(name);
        if (k >= NF_NAME) {
            k = NF_NAME - 1;
            while (k > 0 && ((unsigned char)name[k] & 0xC0) == 0x80) {
                k--;  // (a cut at a whole UTF-8 character)
            }
        }
        memcpy(a->name, name, k);
        a->name[k] = 0;
    }
    if (count) {
        a->n++;
        if (now) {
            a->last = now;
        }
    }
    return a->f;
}

// the filter of the app id (a new id goes into the list); false = not a good id or filter
static inline bool nf_set(nf_list_t *l, const char *id, int f)
{
    if (f < NF_ON || f > NF_OFF) {
        return false;
    }
    const int i = nf_get(l, id);
    if (i < 0) {
        return false;
    }
    l->a[i].f = (uint8_t)f;
    return true;
}

// The app id leaves the list, and its filter with it: it comes back as a new app (ON) with its next notice. false = the
// list does not have it.
static inline bool nf_remove(nf_list_t *l, const char *id)
{
    const int i = id ? nf_find(l, id) : -1;
    if (i < 0) {
        return false;
    }
    l->n--;
    memmove(&l->a[i], &l->a[i + 1], (size_t)(l->n - i) * sizeof l->a[0]);
    return true;
}

// the apps with the most recently used one first: their places in the list go to order (NF_MAX); the count
static inline int nf_order(const nf_list_t *l, uint8_t *order)
{
    for (int i = 0; i < l->n; i++) {
        int k = i;
        for (; k > 0 && l->a[order[k - 1]].use < l->a[i].use; k--) {
            order[k] = order[k - 1];
        }
        order[k] = (uint8_t)i;
    }
    return l->n;
}

// the filter of the app id with no change of the list (an id that it does not have: NF_ON)
static inline int nf_filter(const nf_list_t *l, const char *id)
{
    const int i = id ? nf_find(l, id) : -1;
    return i < 0 ? NF_ON : l->a[i].f;
}

// What a notice of an app does: NF_OFF = it is dropped; NF_LIST = into the list with no banner, sound or wake;
// NF_ON = as before. quiet: the notice is quiet already (on the phone before, silent, or a change of a notice).
static inline int nf_decide(int f, bool quiet)
{
    if (f == NF_OFF) {
        return NF_OFF;
    }
    return f == NF_LIST || quiet ? NF_LIST : NF_ON;
}

// ---------------------------------------------------------------- DO NOT DISTURB
// The window: from, to = minutes after midnight (0..1439); to < from crosses midnight; from == to = no window.
typedef struct {
    bool on;
    int from, to;
} nf_dnd_t;

static inline bool nf_dnd_in(const nf_dnd_t *w, int minute)
{
    if (!w->on || w->from == w->to || minute < 0 || minute >= NF_DAY) {
        return false;
    }
    if (w->from < w->to) {
        return minute >= w->from && minute < w->to;
    }
    return minute >= w->from || minute < w->to;  // (across midnight)
}

// The store value: bit 23 = a window is saved, bit 22 = on, bits 11-21 = from, bits 0-10 = to.
#define NF_DND_SAVED (1u << 23)
static inline uint32_t nf_dnd_pack(const nf_dnd_t *w)
{
    return NF_DND_SAVED | (w->on ? 1u << 22 : 0) | ((uint32_t)w->from & 0x7FF) << 11 | ((uint32_t)w->to & 0x7FF);
}
// false = no window saved (or a bad value)
static inline bool nf_dnd_unpack(uint32_t v, nf_dnd_t *w)
{
    const int from = (int)(v >> 11 & 0x7FF), to = (int)(v & 0x7FF);
    if (!(v & NF_DND_SAVED) || from >= NF_DAY || to >= NF_DAY) {
        return false;
    }
    w->on = (v >> 22 & 1) != 0;
    w->from = from;
    w->to = to;
    return true;
}
// the window of a preset of the older firmware (the store "nt_dnd": 0 = 23:00-07:00, 1 = 22:00-08:00, 2 = OFF)
static inline nf_dnd_t nf_dnd_from_preset(uint32_t preset)
{
    nf_dnd_t w = {true, 23 * 60, 7 * 60};
    if (preset == 1) {
        w.from = 22 * 60;
        w.to = 8 * 60;
    } else if (preset == 2) {
        w.on = false;
    }
    return w;
}
