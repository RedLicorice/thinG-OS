#pragma once
// WHAT PLAYS NOW, for the screen NOW PLAYING of the settings drawer (main/media_hub.h): one record for each source (the
// phone, the board itself, a computer), and the keys that a source takes.
//
// An app that plays music gives media_local() in its enter(): the drawer then shows it as THIS WATCH, and its keys
// reach the app while its panel is open (app_t.run). An app change clears it.
#include <stdbool.h>
#include <stdint.h>

// the keys (the numbers of the RemoteCommandID of Apple's media service: main/ios_proto.h)
enum {
    MEDIA_PLAY,
    MEDIA_PAUSE,
    MEDIA_TOGGLE,
    MEDIA_NEXT,
    MEDIA_PREV,
    MEDIA_VOL_UP,
    MEDIA_VOL_DOWN
};
// the state
enum {
    MEDIA_PAUSED,
    MEDIA_PLAYING
};
typedef struct {
    char player[32];
    char artist[64];
    char album[64];
    char title[80];
    int state;   // MEDIA_PAUSED, MEDIA_PLAYING (-1: not known)
    int volume;  // 0..100 (-1: not known)
    float pos;   // s: the place in the track at the time at (< 0: not known)
    float dur;   // s: its length (0: not known)
    int64_t at;  // ms since the start of the board: the time of pos
} media_now_t;

typedef struct {
    void (*now)(media_now_t *out);  // the app task: the fields that the app knows (the others: not known)
    void (*cmd)(int cmd);           // the app task: MEDIA_* (the volume keys do not come: they are the board's own)
} media_local_t;
// The music of the open app (NULL: none). The record must stay (a static const).
void media_local(const media_local_t *m);
