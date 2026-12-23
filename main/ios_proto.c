// The packets of ANCS, AMS and CTS (see ios_proto.h). No task and no ESP-IDF call here: ios_link.c sends and receives
// them, and the unit test tests/unit/test_ios_proto.c checks them.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ios_proto.h"
#include "tz.h"

// the attribute ids of ANCS (the ones that the board asks for)
enum {
    ATTR_APP_ID = 0,
    ATTR_TITLE = 1,
    ATTR_MESSAGE = 3,
    ATTR_DATE = 5,
    ATTR_POS = 6,
    ATTR_NEG = 7,
};
#define APP_ATTR_NAME 0  // DisplayName of Get App Attributes

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

// a text of n bytes into out (max with the 0): a cut ends at a whole UTF-8 character
static void copy_text(char *out, int max, const uint8_t *s, int n)
{
    if (max <= 0) {
        return;
    }
    if (n > max - 1) {
        n = max - 1;
        while (n > 0 && (s[n] & 0xC0) == 0x80) {
            n--;  // (s[n] is the first byte that is left out: a continuation byte moves the cut back)
        }
    }
    memcpy(out, s, (size_t)n);
    out[n] = 0;
}

// ---------------------------------------------------------------- ANCS
bool ancs_ns_parse(const uint8_t *d, int n, ancs_ns_t *out)
{
    if (!d || n < 8 || d[0] > ANCS_EV_REMOVED) {
        return false;
    }
    out->event = d[0];
    out->flags = d[1];
    out->category = d[2];
    out->count = d[3];
    out->uid = rd32(d + 4);
    return true;
}

int ancs_req_notif(uint8_t *out, int max, uint32_t uid)
{
    const uint8_t tail[] = {ATTR_APP_ID,  ATTR_TITLE, ANCS_TITLE - 1, 0,        ATTR_MESSAGE,
                            ANCS_MSG - 1, 0,          ATTR_DATE,      ATTR_POS, ATTR_NEG};
    const int n = 5 + (int)sizeof tail;
    if (max < n) {
        return 0;
    }
    out[0] = ANCS_CMD_NOTIF_ATTRS;
    wr32(out + 1, uid);
    memcpy(out + 5, tail, sizeof tail);
    return n;
}

int ancs_req_app(uint8_t *out, int max, const char *app_id)
{
    const int l = (int)strlen(app_id);
    const int n = 1 + l + 1 + 1;
    if (!l || max < n) {
        return 0;
    }
    out[0] = ANCS_CMD_APP_ATTRS;
    memcpy(out + 1, app_id, (size_t)l + 1);
    out[n - 1] = APP_ATTR_NAME;
    return n;
}

int ancs_req_action(uint8_t *out, int max, uint32_t uid, int action)
{
    if (max < 6) {
        return 0;
    }
    out[0] = ANCS_CMD_ACTION;
    wr32(out + 1, uid);
    out[5] = (uint8_t)action;
    return 6;
}

void ancs_ds_begin(ancs_ds_t *s, int cmd, int nattr)
{
    s->len = 0;
    s->cmd = cmd;
    s->nattr = nattr;
}

// the offset of the first attribute of the answer (after the command and the uid or the app id); -1 = not yet there
static int attrs_at(const ancs_ds_t *s)
{
    if (s->cmd == ANCS_CMD_NOTIF_ATTRS) {
        return s->len >= 5 ? 5 : -1;
    }
    const uint8_t *z = memchr(s->buf + 1, 0, (size_t)(s->len > 1 ? s->len - 1 : 0));
    return z ? (int)(z - s->buf) + 1 : -1;
}

// the attribute i of a complete answer: its id, its data and its length (false: not there)
static bool attr_get(const ancs_ds_t *s, int i, int *id, const uint8_t **data, int *len)
{
    int p = attrs_at(s);
    for (int k = 0; p >= 0 && k < s->nattr; k++) {
        if (p + 3 > s->len) {
            return false;
        }
        const int l = s->buf[p + 1] | s->buf[p + 2] << 8;
        if (p + 3 + l > s->len) {
            return false;
        }
        if (k == i) {
            *id = s->buf[p];
            *data = s->buf + p + 3;
            *len = l;
            return true;
        }
        p += 3 + l;
    }
    return false;
}

int ancs_ds_feed(ancs_ds_t *s, const uint8_t *d, int n)
{
    if (s->cmd < 0 || n <= 0) {
        return 0;
    }
    if (s->len + n > ANCS_DS_MAX) {
        s->cmd = -1;
        return -1;
    }
    memcpy(s->buf + s->len, d, (size_t)n);
    s->len += n;
    if (s->buf[0] != s->cmd) {
        s->cmd = -1;
        return -1;
    }
    int id;
    const uint8_t *v;
    int l;
    // (complete: the last attribute that the request asked for is all there)
    return attr_get(s, s->nattr - 1, &id, &v, &l) ? 1 : 0;
}

bool ancs_ds_notif(const ancs_ds_t *s, ancs_notif_t *out)
{
    if (s->cmd != ANCS_CMD_NOTIF_ATTRS || s->len < 5) {
        return false;
    }
    memset(out, 0, sizeof *out);
    out->uid = rd32(s->buf + 1);
    for (int i = 0; i < s->nattr; i++) {
        int id, l;
        const uint8_t *v;
        if (!attr_get(s, i, &id, &v, &l)) {
            return false;
        }
        switch (id) {
        case ATTR_APP_ID:
            copy_text(out->app_id, sizeof out->app_id, v, l);
            break;
        case ATTR_TITLE:
            copy_text(out->title, sizeof out->title, v, l);
            break;
        case ATTR_MESSAGE:
            copy_text(out->message, sizeof out->message, v, l);
            break;
        case ATTR_DATE:
            copy_text(out->date, sizeof out->date, v, l);
            break;
        case ATTR_POS:
            copy_text(out->pos, sizeof out->pos, v, l);
            break;
        case ATTR_NEG:
            copy_text(out->neg, sizeof out->neg, v, l);
            break;
        default:
            break;
        }
    }
    return true;
}

bool ancs_ds_app(const ancs_ds_t *s, char *app_id, int id_max, char *name, int name_max)
{
    int id, l;
    const uint8_t *v;
    const int a = attrs_at(s);
    if (s->cmd != ANCS_CMD_APP_ATTRS || a < 0 || !attr_get(s, 0, &id, &v, &l) || id != APP_ATTR_NAME) {
        return false;
    }
    copy_text(app_id, id_max, s->buf + 1, a - 2);
    copy_text(name, name_max, v, l);
    return true;
}

// ---------------------------------------------------------------- AMS
// the ids of the entities and of their attributes
enum {
    ENT_PLAYER = 0,
    ENT_TRACK = 2,
};
const uint8_t AMS_REG_PLAYER[AMS_REG_PLAYER_N] = {ENT_PLAYER, 0, 1, 2};  // Name, PlaybackInfo, Volume
const uint8_t AMS_REG_TRACK[AMS_REG_TRACK_N] = {ENT_TRACK, 0, 1, 2, 3};  // Artist, Album, Title, Duration

void ams_reset(media_now_t *m)
{
    memset(m, 0, sizeof *m);
    m->state = -1;
    m->volume = -1;
    m->pos = -1;
}

// a text field of the update: true when it changed
static bool set_text(char *f, int max, const uint8_t *v, int l)
{
    char t[96];
    copy_text(t, max < (int)sizeof t ? max : (int)sizeof t, v, l);
    if (!strcmp(f, t)) {
        return false;
    }
    strcpy(f, t);
    return true;
}

bool ams_apply(media_now_t *m, const uint8_t *d, int n)
{
    if (!d || n < 3) {
        return false;
    }
    const uint8_t ent = d[0], attr = d[1];
    const uint8_t *v = d + 3;
    const int l = n - 3;
    char num[24];
    copy_text(num, sizeof num, v, l);
    if (ent == ENT_PLAYER) {
        if (attr == 0) {
            return set_text(m->player, sizeof m->player, v, l);
        }
        if (attr == 1) {                                                                 // "state,rate,elapsed"
            const int st = !num[0] ? -1 : num[0] == '0' ? MEDIA_PAUSED : MEDIA_PLAYING;  // (2, 3: it winds)
            const char *c1 = strchr(num, ','), *c2 = c1 ? strchr(c1 + 1, ',') : NULL;
            const float pos = c2 && c2[1] ? strtof(c2 + 1, NULL) : -1;
            const bool ch = st != m->state || pos != m->pos;
            m->state = st;
            m->pos = pos;
            return ch;
        }
        if (attr == 2) {  // "0.0" .. "1.0"
            const int vol = num[0] ? (int)(strtod(num, NULL) * 100.0 + 0.5) : -1;
            const bool ch = vol != m->volume;
            m->volume = vol;
            return ch;
        }
        return false;
    }
    if (ent == ENT_TRACK) {
        if (attr == 0) {
            return set_text(m->artist, sizeof m->artist, v, l);
        }
        if (attr == 1) {
            return set_text(m->album, sizeof m->album, v, l);
        }
        if (attr == 2) {
            return set_text(m->title, sizeof m->title, v, l);
        }
        if (attr == 3) {  // the seconds, "213.4"
            const float dur = num[0] ? strtof(num, NULL) : 0;
            const bool ch = dur != m->dur;
            m->dur = dur;
            return ch;
        }
    }
    return false;
}

// ---------------------------------------------------------------- CTS
bool cts_parse(const uint8_t *d, int n, cts_time_t *t)
{
    if (!d || n < 7) {
        return false;
    }
    t->y = d[0] | d[1] << 8;
    t->mo = d[2];
    t->d = d[3];
    t->h = d[4];
    t->mi = d[5];
    t->s = d[6];
    return t->y >= 2020 && t->y < 2200 && t->mo >= 1 && t->mo <= 12 && t->d >= 1 && t->d <= 31 && t->h < 24 &&
           t->mi < 60 && t->s < 60;
}

bool cts_lti_parse(const uint8_t *d, int n, int *offset_s)
{
    if (!d || n < 2 || (int8_t)d[0] == -128) {
        return false;
    }
    const int dst = d[1] == 255 ? 0 : d[1];  // (0, 2, 4, 8: + 0, 0.5, 1, 2 hours)
    *offset_s = ((int8_t)d[0] + dst) * 900;
    return true;
}

int64_t cts_epoch(const cts_time_t *t)
{
    return tz_days(t->y, t->mo, t->d) * 86400 + t->h * 3600 + t->mi * 60 + t->s;
}

bool ancs_date_parse(const char *s, cts_time_t *t)
{
    if (!s || strlen(s) < 15 || s[8] != 'T') {
        return false;
    }
    for (int i = 0; i < 15; i++) {
        if (i != 8 && (s[i] < '0' || s[i] > '9')) {
            return false;
        }
    }
    const int y = atoi(s) / 10000;  // (atoi stops at the 'T')
    uint8_t b[7] = {(uint8_t)y, (uint8_t)(y >> 8)};
    for (int i = 0; i < 5; i++) {
        const char *p = i < 2 ? s + 4 + 2 * i : s + 9 + 2 * (i - 2);
        b[2 + i] = (uint8_t)((p[0] - '0') * 10 + p[1] - '0');
    }
    return cts_parse(b, sizeof b, t);  // (the same checks of the fields)
}

// ---------------------------------------------------------------- the pairing
const char *ble_enc_error_text(int status)
{
    // (the values of NimBLE: BLE_HS_ETIMEOUT, BLE_HS_ERR_HCI_BASE, BLE_HS_ERR_SM_US_BASE, BLE_HS_ERR_SM_PEER_BASE)
    static const char *const SMP[] = {"?",
                                      "passkey entry failed",
                                      "OOB not available",
                                      "authentication requirements",
                                      "confirm value failed",
                                      "pairing not supported",
                                      "encryption key size",
                                      "command not supported",
                                      "unspecified reason",
                                      "repeated attempts",
                                      "invalid parameters",
                                      "DHKey check failed",
                                      "numeric comparison failed"};
    const int base = status & ~0xFF, code = status & 0xFF;
    if (status == 13) {
        return "SMP timeout: no pairing within 30 s";
    }
    if (base == 0x200) {
        return code == 0x06   ? "PIN or key missing: the phone forgot the bond"
               : code == 0x05 ? "authentication failure"
               : code == 0x3D ? "MIC failure: the keys do not match"
               : code == 0x08 ? "the link timed out"
                              : "HCI error";
    }
    if (base == 0x300 || base == 0x400) {
        // (the reason of the side that stopped the pairing: 0x3.. the board, 0x4.. the phone)
        return code < (int)(sizeof SMP / sizeof SMP[0]) ? SMP[code] : "an SMP reason";
    }
    return "unknown";
}
