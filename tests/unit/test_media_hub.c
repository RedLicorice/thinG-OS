// The unit test of the sources of the music (main/media_hub.c): the messages of a device, the choice of the source, the
// keys, the place in the track. The fakes below: the phone, the store, the volume of the board.
// Build and run: python tests/unit/run.py
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "media_hub.h"
#include "ios_link.h"
#include "tfn/settings.h"

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

settings_t g_settings = {.volume = 50};
static uint32_t s_store;
uint32_t store_get(const char *key, uint32_t def)
{
    (void)key;
    return s_store ? s_store : def;
}
void store_set(const char *key, uint32_t v)
{
    (void)key;
    s_store = v;
}
void settings_save(void)
{
}
void audio_set_volume(int v)
{
    (void)v;
}
int64_t esp_timer_get_time(void)
{
    return 5000000;
}

static char s_sent[64];
static int s_sent_fd = -1;
static bool s_open = true;
static void fake_send(int fd, const char *t)
{
    s_sent_fd = fd;
    snprintf(s_sent, sizeof s_sent, "%s", t);
}
static bool fake_alive(int fd)
{
    (void)fd;
    return s_open;
}
static int s_cmd = -1;
static void app_now(media_now_t *m)
{
    m->state = MEDIA_PLAYING;
    strcpy(m->title, "LOOP 1");
}
static void app_cmd(int c)
{
    s_cmd = c;
}
static bool msg(int fd, const char *j)
{
    return media_dev_msg(fd, j, (int)strlen(j), 1000);
}

int main(void)
{
    static const media_local_t APP = {app_now, app_cmd};
    media_src_t l[MEDIA_SRCS];
    media_dev_link(fake_send, fake_alive);
    CHECK(media_list(l) == 2 && l[0].id == MEDIA_SRC_PHONE && !l[0].here && l[1].id == MEDIA_SRC_BOARD && !l[1].here);
    CHECK(media_current(l, 2) == 0);  // (nothing is here: the phone)

    // a device: first its name, then what plays
    CHECK(!msg(7, "{\"title\":\"x\"}") && !msg(7, "[1]") && !msg(7, "") && !msg(7, "{\"hello\":\"\"}"));
    CHECK(msg(7, "{\"hello\":\"DESK\"}"));
    CHECK(msg(7, "{\"player\":\"Brave\",\"title\":\"Caff\\u00e8\",\"artist\":\"A\",\"state\":1,\"vol\":40,\"pos\":10.5,"
                 "\"dur\":60}"));
    CHECK(media_list(l) == 3 && l[2].here && !strcmp(l[2].name, "DESK") && !strcmp(l[2].now.title, "Caff\xc3\xa8"));
    CHECK(l[2].now.volume == 40 && l[2].now.state == MEDIA_PLAYING && l[2].id >= MEDIA_SRC_DEV);
    CHECK(fabsf(media_pos(&l[2].now, 3000) - 12.5f) < 0.01f && media_pos(&l[2].now, 900000) == 60);
    CHECK(media_current(l, 3) == 2);  // (no choice: the one that plays)

    // its keys; the choice stays while the device is here
    media_cmd(&l[2], MEDIA_NEXT);
    CHECK(s_sent_fd == 7 && !strcmp(s_sent, "{\"cmd\":\"next\"}"));
    media_local(&APP);
    CHECK(media_list(l) == 3 && l[1].here && media_current(l, 3) == 1 && l[1].now.volume == 50);
    media_choose(l[2].id);
    CHECK(media_current(l, 3) == 2);
    media_cmd(&l[1], MEDIA_TOGGLE);
    CHECK(s_cmd == MEDIA_TOGGLE);
    s_cmd = -1;
    media_cmd(&l[1], MEDIA_VOL_UP);
    CHECK(s_cmd == -1 && g_settings.volume == 55);  // (the volume of the board)

    // a click of the volume, and a place in the track: the board shows them before the device answers
    CHECK(media_can_seek(&l[2]) && !media_can_seek(&l[0]) && !media_can_seek(&l[1]));
    media_cmd(&l[2], MEDIA_VOL_UP);
    CHECK(!strcmp(s_sent, "{\"cmd\":\"vol_up\"}") && media_list(l) == 3 && l[2].now.volume == 45);
    media_seek(&l[2], 30.5f, 1);
    CHECK(!strcmp(s_sent, "{\"cmd\":\"seek\",\"to\":30.5}") && media_list(l) == 3);
    CHECK(fabsf(media_pos(&l[2].now, 5000) - 30.5f) < 0.01f);  // (5000: the time of the fake clock)
    media_seek(&l[2], 90, 1);
    CHECK(!strcmp(s_sent, "{\"cmd\":\"seek\",\"to\":60.0}"));  // (not after the end)

    // the same name again (a new socket): one entry; another socket cannot write to it
    CHECK(msg(9, "{\"hello\":\"DESK\"}") && media_list(l) == 3 && l[2].now.state == -1);
    CHECK(!msg(7, "{\"title\":\"old\"}") && msg(9, "{\"state\":0,\"vol\":900,\"pos\":-1}"));
    CHECK(media_list(l) == 3 && l[2].now.volume == -1 && l[2].now.state == MEDIA_PAUSED && media_pos(&l[2].now, 1) < 0);
    s_open = false;  // the socket closed: the entry goes, the choice waits
    CHECK(media_list(l) == 2 && media_current(l, 2) == 1);
    s_open = true;
    CHECK(msg(11, "{\"hello\":\"DESK\"}") && media_list(l) == 3 && media_current(l, 3) == 2);

    // the table is full
    CHECK(msg(12, "{\"hello\":\"B\"}") && msg(13, "{\"hello\":\"C\"}") && msg(14, "{\"hello\":\"D\"}"));
    CHECK(!msg(15, "{\"hello\":\"E\"}") && media_list(l) == MEDIA_SRCS);
    media_dev_gone(12);
    CHECK(msg(15, "{\"hello\":\"E\"}") && media_list(l) == MEDIA_SRCS);

    // the load of a computer: the board asks only while a face shows it, and an old load does not count
    pc_load_t p;
    media_choose(l[2].id);  // (DESK on the socket 11)
    s_sent[0] = 0;
    CHECK(!media_pc_load(&p, 50000) && s_sent_fd == 11 && !strcmp(s_sent, "{\"cmd\":\"load\",\"to\":25}"));
    s_sent[0] = 0;
    CHECK(!media_pc_load(&p, 51000) && !s_sent[0]);
    static const char LOAD[] =
            "{\"load\":[{\"n\":\"CPU\",\"v\":37,\"m\":-1,\"t\":71,\"s\":\"\"},{\"n\":\"A LONG NAME OF A GPU\",\"v\":120,"
            "\"m\":93,\"t\":-1,\"s\":\"7.4/8 GB\"},{}],\"disks\":[{\"n\":\"/\",\"v\":79,\"t\":40}]}";
    CHECK(media_dev_msg(11, LOAD, sizeof LOAD - 1, 51000) && !media_dev_msg(77, LOAD, sizeof LOAD - 1, 51000));
    CHECK(media_pc_load(&p, 52000) && !strcmp(p.gauge[0].name, "CPU") && p.gauge[0].pct == 37 && p.gauge[0].temp == 71);
    CHECK(p.gauge[1].pct == 100 && p.gauge[1].mem == 93 && p.gauge[1].temp == -1 && strlen(p.gauge[1].name) == 13);
    CHECK(!strcmp(p.gauge[1].text, "7.4/8 GB") && !p.gauge[2].name[0] && !p.gauge[3].name[0]);
    CHECK(p.disks == 1 && !strcmp(p.disk[0].name, "/") && p.disk[0].pct == 79 && p.disk[0].temp == 40);
    CHECK(!s_sent[0] && media_pc_load(&p, 60000) && s_sent[0]);  // (it asks again)
    CHECK(!media_pc_load(&p, 64000));
    CHECK(media_list(l) == MEDIA_SRCS && l[2].now.state == -1);  // (a load does not change what plays)
    s_open = false;
    media_list(l);  // (all the devices go)
    CHECK(!media_pc_load(&p, 52000));
    printf("MEDIA HUB %s\n", s_fail ? "FAILED" : "OK");
    return s_fail != 0;
}
