// The sources of the music (see media_hub.h). The devices come from the web task, the rest is the app task; a spin lock
// guards the table of the devices.
#include "media_hub.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "audio.h"
#include "ios_link.h"
#include "settings.h"
#include "tfn_util.h"
#include "../libs/tfnet/tfnet.h"
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
#define LOCK()   taskENTER_CRITICAL(&s_mux)
#define UNLOCK() taskEXIT_CRITICAL(&s_mux)
#else
#define LOCK()   (void)0
#define UNLOCK() (void)0
#endif

typedef struct {
    int fd;  // the socket (the entry is free when name is "")
    char name[MEDIA_NAME];
    media_now_t now;
    int64_t asked;    // ms: the board asked for the load (0 = never)
    int64_t load_at;  // ms: the last load (0 = none)
    pc_load_t load;
} dev_t_;

#define LOAD_ASK_MS 10000  // ask again after this time,
#define LOAD_FOR_S  25     // for so long: a board that goes away gets no more
#define LOAD_OLD_MS 12000  // an older load is not true any more

static dev_t_ s_dev[MEDIA_DEVS];
static const media_local_t *s_local;
static void (*s_send)(int fd, const char *text);
static bool (*s_alive)(int fd);

static void now_clear(media_now_t *m)
{
    memset(m, 0, sizeof *m);
    m->state = m->volume = -1;
    m->pos = -1;
}
static uint32_t dev_id(const char *name)
{
    uint32_t h = 2166136261u;
    for (const char *p = name; *p; p++) {
        h = (h ^ (uint8_t)*p) * 16777619u;
    }
    return h < MEDIA_SRC_DEV ? h + MEDIA_SRC_DEV : h;
}

void media_local(const media_local_t *m)
{
    s_local = m;
}

float media_pos(const media_now_t *m, int64_t now)
{
    if (m->pos < 0) {
        return -1;
    }
    const float p = m->pos + (m->state == MEDIA_PLAYING ? (float)(now - m->at) / 1000.0f : 0);
    return m->dur > 0 && p > m->dur ? m->dur : p;
}

// ---------------------------------------------------------------- the list
static void src_board(media_src_t *s)
{
    s->id = MEDIA_SRC_BOARD;
    snprintf(s->name, sizeof s->name, "THIS WATCH");
    now_clear(&s->now);
    s->here = s_local != NULL;
    if (s_local) {
        s->now.at = tfn_now_ms();
        s_local->now(&s->now);
    }
    s->now.volume = g_settings.volume > 100 ? 100 : g_settings.volume;
}
int media_list(media_src_t *out)
{
    memset(out, 0, MEDIA_SRCS * sizeof *out);
    ios_status_t st;
    ios_link_status(&st);
    out[0].id = MEDIA_SRC_PHONE;
    snprintf(out[0].name, sizeof out[0].name, "%.*s", MEDIA_NAME - 1, st.peer[0] ? st.peer : "IPHONE");
    out[0].here = ios_link_media(&out[0].now);
    src_board(&out[1]);
    int n = 2;
    for (int i = 0; i < MEDIA_DEVS; i++) {
        LOCK();
        const dev_t_ d = s_dev[i];
        UNLOCK();
        if (!d.name[0]) {
            continue;
        }
        if (s_alive && !s_alive(d.fd)) {
            media_dev_gone(d.fd);
            continue;
        }
        out[n].id = dev_id(d.name);
        memcpy(out[n].name, d.name, sizeof d.name);
        out[n].here = true;
        out[n++].now = d.now;
    }
    return n;
}
int media_current(const media_src_t *l, int n)
{
    const uint32_t id = store_get("md_src", 0);
    int plays = -1, here = -1;
    for (int i = 0; i < n; i++) {
        if (l[i].here && l[i].id == id) {
            return i;
        }
        if (l[i].here && here < 0) {
            here = i;
        }
        if (l[i].here && l[i].now.state == MEDIA_PLAYING && plays < 0) {
            plays = i;
        }
    }
    return plays >= 0 ? plays : here >= 0 ? here : 0;
}
void media_choose(uint32_t id)
{
    store_set("md_src", id);
}

// the socket of the device s (-1: it is gone); it also gets the new state of now at once: the device tells the true one
// some 0.1 s later, and the next click of a fast turn must start from here
static int dev_change(const media_src_t *s, const media_now_t *now)
{
    int fd = -1;
    LOCK();
    for (int i = 0; i < MEDIA_DEVS; i++) {
        if (s_dev[i].name[0] && dev_id(s_dev[i].name) == s->id) {
            fd = s_dev[i].fd;
            s_dev[i].now.volume = now->volume;
            s_dev[i].now.pos = now->pos;
            s_dev[i].now.at = now->at;
        }
    }
    UNLOCK();
    return fd;
}

bool media_can_seek(const media_src_t *s)
{
    return s->here && s->id != MEDIA_SRC_BOARD && s->now.dur > 0 && s->now.pos >= 0;
}
void media_seek(const media_src_t *s, float to, int way)
{
    enum {
        SKIP_FORWARD = 9,  // (RemoteCommandID of Apple's media service)
        SKIP_BACKWARD = 10
    };
    if (!media_can_seek(s)) {
        return;
    }
    if (s->id == MEDIA_SRC_PHONE) {
        for (int i = abs(way); i > 0; i--) {
            ios_link_media_cmd(way > 0 ? SKIP_FORWARD : SKIP_BACKWARD);
        }
        return;
    }
    media_now_t now = s->now;
    now.pos = to < 0 ? 0 : to > now.dur ? now.dur : to;
    now.at = tfn_now_ms();
    const int fd = dev_change(s, &now);
    if (fd >= 0 && s_send) {
        char b[40];
        snprintf(b, sizeof b, "{\"cmd\":\"seek\",\"to\":%.1f}", (double)now.pos);
        s_send(fd, b);
    }
}

void media_cmd(const media_src_t *s, int cmd)
{
    static const char *const NAME[] = {"play", "pause", "toggle", "next", "prev", "vol_up", "vol_down"};
    if (cmd < MEDIA_PLAY || cmd > MEDIA_VOL_DOWN || !s->here) {
        return;
    }
    if (s->id == MEDIA_SRC_PHONE) {
        ios_link_media_cmd(cmd);
    } else if (s->id != MEDIA_SRC_BOARD) {
        media_now_t now = s->now;
        if (now.volume >= 0 && (cmd == MEDIA_VOL_UP || cmd == MEDIA_VOL_DOWN)) {
            const int v = now.volume + (cmd == MEDIA_VOL_UP ? 5 : -5);
            now.volume = v < 0 ? 0 : v > 100 ? 100 : v;
        }
        const int fd = dev_change(s, &now);
        if (fd >= 0 && s_send) {
            char b[40];
            snprintf(b, sizeof b, "{\"cmd\":\"%s\"}", NAME[cmd]);
            s_send(fd, b);
        }
    } else if (cmd == MEDIA_VOL_UP || cmd == MEDIA_VOL_DOWN) {
        const int v = g_settings.volume + (cmd == MEDIA_VOL_UP ? 5 : -5);
        g_settings.volume = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
        audio_set_volume(g_settings.volume);
        settings_save();
    } else if (s_local) {
        s_local->cmd(cmd);
    }
}

// ---------------------------------------------------------------- the devices
void media_dev_link(void (*send)(int fd, const char *text), bool (*alive)(int fd))
{
    s_send = send;
    s_alive = alive;
}
void media_dev_gone(int fd)
{
    LOCK();
    for (int i = 0; i < MEDIA_DEVS; i++) {
        if (s_dev[i].fd == fd) {
            s_dev[i].name[0] = 0;
            s_dev[i].fd = -1;
        }
    }
    UNLOCK();
}
// a new device: its old entry (the same name: it connected again), else a free one, else none
static bool dev_hello(int fd, const char *name)
{
    media_dev_gone(fd);
    LOCK();
    int at = -1;
    for (int i = 0; i < MEDIA_DEVS; i++) {
        if (!strcmp(s_dev[i].name, name)) {
            at = i;
            break;
        }
        if (!s_dev[i].name[0] && at < 0) {
            at = i;
        }
    }
    if (at >= 0) {
        s_dev[at].fd = fd;
        memcpy(s_dev[at].name, name, MEDIA_NAME);
        now_clear(&s_dev[at].now);
        s_dev[at].asked = s_dev[at].load_at = 0;
    }
    UNLOCK();
    return at >= 0;
}

// ---------------------------------------------------------------- the load of a computer
static int pct_of(tn_js_t v)
{
    const double d = tn_js_num(v, -1);
    return d < 0 ? -1 : d > 100 ? 100 : (int)d;
}
static int16_t temp_of(tn_js_t v)
{
    const double d = tn_js_num(v, -1);
    return d < 0 || d > 200 ? -1 : (int16_t)d;
}
static bool dev_load(int fd, tn_js_t r, int64_t now)
{
    pc_load_t l = {0};
    const tn_js_t g = tn_js_key(r, "load"), d = tn_js_key(r, "disks");
    for (int i = 0; i < PC_GAUGES; i++) {
        const tn_js_t e = tn_js_at(g, i);
        tn_js_str(tn_js_key(e, "n"), l.gauge[i].name, sizeof l.gauge[i].name);
        tn_js_str(tn_js_key(e, "s"), l.gauge[i].text, sizeof l.gauge[i].text);
        l.gauge[i].pct = (int8_t)pct_of(tn_js_key(e, "v"));
        l.gauge[i].mem = (int8_t)pct_of(tn_js_key(e, "m"));
        l.gauge[i].temp = temp_of(tn_js_key(e, "t"));
    }
    const int n = tn_js_len(d);
    for (l.disks = 0; l.disks < n && l.disks < PC_DISKS; l.disks++) {
        const tn_js_t e = tn_js_at(d, l.disks);
        tn_js_str(tn_js_key(e, "n"), l.disk[l.disks].name, sizeof l.disk[0].name);
        l.disk[l.disks].pct = (int8_t)pct_of(tn_js_key(e, "v"));
        l.disk[l.disks].temp = temp_of(tn_js_key(e, "t"));
    }
    bool known = false;
    LOCK();
    for (int i = 0; i < MEDIA_DEVS; i++) {
        if (s_dev[i].name[0] && s_dev[i].fd == fd) {
            s_dev[i].load = l;
            s_dev[i].load_at = now > 0 ? now : 1;
            known = true;
        }
    }
    UNLOCK();
    return known;
}
bool media_pc_load(pc_load_t *out, int64_t now)
{
    const uint32_t id = store_get("md_src", 0);
    int at = -1, fd = -1;
    bool ask = false, ok = false;
    LOCK();
    for (int i = 0; i < MEDIA_DEVS; i++) {
        if (s_dev[i].name[0] && (at < 0 || dev_id(s_dev[i].name) == id)) {
            at = i;
        }
    }
    if (at >= 0) {
        dev_t_ *d = &s_dev[at];
        fd = d->fd;
        ask = !d->asked || now - d->asked >= LOAD_ASK_MS;
        d->asked = ask ? now : d->asked;
        ok = d->load_at && now - d->load_at < LOAD_OLD_MS;
        *out = d->load;
    }
    UNLOCK();
    if (ask && s_send) {
        char b[40];
        snprintf(b, sizeof b, "{\"cmd\":\"load\",\"to\":%d}", LOAD_FOR_S);
        s_send(fd, b);
    }
    return ok;
}
bool media_dev_msg(int fd, const char *json, int n, int64_t now)
{
    const tn_js_t r = tn_js_root(json, n);
    if (!r.p || *r.p != '{') {
        return false;
    }
    char name[MEDIA_NAME] = "";
    if (tn_js_ok(tn_js_key(r, "hello"))) {
        tn_js_str(tn_js_key(r, "hello"), name, sizeof name);
        return name[0] && dev_hello(fd, name);
    }
    if (tn_js_ok(tn_js_key(r, "load"))) {
        return dev_load(fd, r, now);
    }
    media_now_t m;
    now_clear(&m);
    tn_js_str(tn_js_key(r, "player"), m.player, sizeof m.player);
    tn_js_str(tn_js_key(r, "title"), m.title, sizeof m.title);
    tn_js_str(tn_js_key(r, "artist"), m.artist, sizeof m.artist);
    tn_js_str(tn_js_key(r, "album"), m.album, sizeof m.album);
    const double st = tn_js_num(tn_js_key(r, "state"), -1), vol = tn_js_num(tn_js_key(r, "vol"), -1);
    const double pos = tn_js_num(tn_js_key(r, "pos"), -1), dur = tn_js_num(tn_js_key(r, "dur"), 0);
    m.state = st == 1 ? MEDIA_PLAYING : st == 0 ? MEDIA_PAUSED : -1;
    m.volume = vol >= 0 && vol <= 100 ? (int)vol : -1;
    m.pos = pos >= 0 && pos < 1e6 ? (float)pos : -1;
    m.dur = dur > 0 && dur < 1e6 ? (float)dur : 0;
    m.at = now;
    bool known = false;
    LOCK();
    for (int i = 0; i < MEDIA_DEVS; i++) {
        if (s_dev[i].name[0] && s_dev[i].fd == fd) {
            s_dev[i].now = m;
            known = true;
        }
    }
    UNLOCK();
    return known;
}
