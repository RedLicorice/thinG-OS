// The unit test of the two copies of the file table of /data (main/fat_mirror.h): each point where a power loss can stop
// a write of the table, a power loss in the repair, and volumes that the repair must not touch.
// Build and run: python tests/unit/run.py
#include "fat_mirror.h"
#include <stdio.h>

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

#define SZ 4096
#define LEN 2  // the sectors of one copy
static uint8_t s_disk[8][SZ], s_a[SZ], s_b[SZ], s_old[SZ], s_new[SZ];
static int s_writes, s_cut;  // s_cut >= 0: the next write stops after so many bytes

static bool rd(void *ctx, uint32_t s, void *buf)
{
    (void)ctx;
    memcpy(buf, s_disk[s], SZ);
    return true;
}

// (as the flash: the sector is erased first)
static bool wr(void *ctx, uint32_t s, const void *buf)
{
    (void)ctx;
    s_writes++;
    memset(s_disk[s], 0xFF, SZ);
    memcpy(s_disk[s], buf, s_cut < 0 ? SZ : (size_t)s_cut);
    const bool ok = s_cut < 0;
    s_cut = -1;
    return ok;
}

static const fat_mirror_io_t IO = {rd, wr, NULL, SZ, 8};

static void volume(void)
{
    memset(s_disk, 0, sizeof s_disk);
    uint8_t *v = s_disk[0];
    v[0] = 0xEB;
    v[12] = SZ >> 8;
    v[14] = 1;
    v[16] = 2;
    v[22] = LEN;
    v[510] = 0x55;
    v[511] = 0xAA;
    // the table before and after a change: files up to byte 1420 (12 bits for a cluster), then free clusters
    memset(s_old, 0, SZ);
    for (int i = 0; i < 1420; i++) {
        s_old[i] = (uint8_t)(i * 7 + 1);
    }
    memcpy(s_new, s_old, SZ);
    s_new[270] ^= 0x5A;
    s_new[1421] = 0xFF;
    for (int i = 0; i < LEN; i++) {
        memcpy(s_disk[1 + i], s_old, SZ);
        memcpy(s_disk[1 + LEN + i], s_old, SZ);
    }
    s_writes = 0;
    s_cut = -1;
}

int main(void)
{
    int lost;
    volume();
    CHECK(fat_mirror_repair(&IO, s_a, s_b, &lost) == 0 && lost == 0 && s_writes == 0);

    // a power loss in the write of the first copy: the old table comes back. In the write of the second: the new one stays
    for (int sec = 0; sec < LEN; sec++) {
        for (int cut = 0; cut < SZ; cut += 64) {
            volume();
            s_cut = cut;
            wr(NULL, 1 + sec, s_new);
            CHECK(fat_mirror_repair(&IO, s_a, s_b, &lost) == 1 && lost == 1);
            CHECK(!memcmp(s_disk[1 + sec], s_old, SZ) && !memcmp(s_disk[1 + LEN + sec], s_old, SZ));

            volume();
            wr(NULL, 1 + sec, s_new);
            s_cut = cut;
            wr(NULL, 1 + LEN + sec, s_new);
            CHECK(fat_mirror_repair(&IO, s_a, s_b, &lost) == 1 && lost == 0);
            CHECK(!memcmp(s_disk[1 + sec], s_new, SZ) && !memcmp(s_disk[1 + LEN + sec], s_new, SZ));
        }
    }

    // a power loss between the two writes: the new table stays
    volume();
    wr(NULL, 1, s_new);
    CHECK(fat_mirror_repair(&IO, s_a, s_b, &lost) == 1 && lost == 0 && !memcmp(s_disk[1 + LEN], s_new, SZ));

    // a power loss in the repair: the next start does it again
    volume();
    s_cut = 1088;
    wr(NULL, 1, s_new);
    s_cut = 640;
    CHECK(fat_mirror_repair(&IO, s_a, s_b, &lost) == -1);
    CHECK(fat_mirror_repair(&IO, s_a, s_b, &lost) == 1 && lost == 1 && !memcmp(s_disk[1], s_old, SZ));

    // not for the repair: no FAT volume, one copy only, another sector size, a table outside the volume
    for (int k = 0; k < 4; k++) {
        volume();
        s_disk[1][0] ^= 1;
        s_disk[0][k == 0 ? 510 : k == 1 ? 16 : k == 2 ? 12 : 22] = k == 1 ? 1 : k == 3 ? 200 : 2;
        CHECK(fat_mirror_repair(&IO, s_a, s_b, &lost) == -1 && s_writes == 0);
    }

    printf(s_fail ? "FAT MIRROR: %d FAIL\n" : "FAT MIRROR OK\n", s_fail);
    return s_fail != 0;
}
