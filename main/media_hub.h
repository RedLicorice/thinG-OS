#pragma once
// THE SOURCES OF THE MUSIC: the paired iPhone (ios_link.h), the open app of the board (tfn/media.h), and each device that
// is connected to the web socket /ws/media (web_media.c; a computer: sdk/tools/media_agent.py). The drawer shows one of
// them (NOW PLAYING) and sends its keys there. The choice of the user stays (store "md_src"); while that source is away,
// the one that plays now shows.
#include <stdbool.h>
#include <stdint.h>
#include "tfn/media.h"

#define MEDIA_DEVS 4                 // the connected devices
#define MEDIA_SRCS (2 + MEDIA_DEVS)  // the phone, the board, the devices
#define MEDIA_NAME 24

enum {
    MEDIA_SRC_PHONE = 1,
    MEDIA_SRC_BOARD = 2,
    MEDIA_SRC_DEV = 16  // (and up: a hash of the name of the device)
};
// THE LOAD OF A COMPUTER (the face COMPUTER): a device sends it only while the board asks
#define PC_GAUGES 4  // the places: at the top the processor and a GPU, under them the memory and the second GPU
#define PC_DISKS  6
typedef struct {
    char name[14];  // "" = nothing at this place
    int8_t pct;     // the load, 0..100 (-1 = not known, also under)
    int8_t mem;     // the part of its memory that is in use (a GPU)
    int16_t temp;   // degrees C
    char text[16];  // the memory in use and all of it: "19/31 GB"
} pc_gauge_t;
typedef struct {
    char name[14];
    int8_t pct;
    int16_t temp;
} pc_disk_t;
typedef struct {
    pc_gauge_t gauge[PC_GAUGES];
    pc_disk_t disk[PC_DISKS];
    int disks;
} pc_load_t;
typedef struct {
    uint32_t id;  // MEDIA_SRC_*
    char name[MEDIA_NAME];
    bool here;  // connected (the phone), an app that plays (the board)
    media_now_t now;
} media_src_t;

// The app task. The sources: the phone and the board always, then the devices; the count (MEDIA_SRCS at most)
int media_list(media_src_t *out);
int media_current(const media_src_t *l, int n);  // the place in the list of the source that the drawer shows
void media_choose(uint32_t id);
void media_cmd(const media_src_t *s, int cmd);
// true = media_seek() works: a phone or a device that tells the place in the track and its length
bool media_can_seek(const media_src_t *s);
// go to the second to of the track; way = the clicks of the knob to it: a phone knows no place, only a skip (of 10 or
// 15 s, as its player has it) for each click
void media_seek(const media_src_t *s, float to, int way);
// the place in the track now, in s (< 0: not known)
float media_pos(const media_now_t *m, int64_t now);

// The load of the computer that NOW PLAYING would take (else of the first device). A face calls it for each frame: it
// also asks the computer to go on. false = no computer, or no answer yet.
bool media_pc_load(pc_load_t *out, int64_t now);

// web_media.c (the web task). A text message of the device on the socket fd:
//   {"hello":"<name>"}  first; then, at each change:
//   {"player":"","title":"","artist":"","album":"","state":0|1,"vol":0..100,"pos":s,"dur":s}
// and the board sends {"cmd":"play"|"pause"|"toggle"|"next"|"prev"|"vol_up"|"vol_down"}, and {"cmd":"seek","to":s} to
// a device that gave a pos and a dur. {"cmd":"load","to":s} asks a computer for its load for the next s seconds:
//   {"load":[{"n":"CPU","v":37,"m":-1,"t":71,"s":""},..],"disks":[{"n":"/","v":79,"t":40},..]}  ({} = an empty place)
// false = a bad message.
bool media_dev_msg(int fd, const char *json, int n, int64_t now);
void media_dev_gone(int fd);
// send: a text to the device of fd (from the app task); alive: false when its socket is closed
void media_dev_link(void (*send)(int fd, const char *text), bool (*alive)(int fd));
