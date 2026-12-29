// THE TWO COPIES OF THE FILE TABLE OF /data (inside the OS). A FAT volume has its table (which clusters belong to which
// file) two times. FatFs writes a sector of the first copy, then the same sector of the second one, but it reads only the
// first copy. The flash erases a sector before it writes it, so a restart or a power loss in between leaves a torn
// sector: a good start, then only 0xFF. With a torn first copy, the files of that part of the table cannot be read, and
// the next write puts the damage into the second copy too.
// The two writes are one after the other, so one copy is always whole. fat_mirror_repair() runs at the mount, before
// FatFs reads the table, and makes the two copies equal again from the whole one.
// It has no ESP-IDF in it: storage.c gives the read and the write of a sector (tests/unit/test_fat_mirror.c gives an
// array).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// The flash driver writes blocks of 64 bytes, so a torn sector ends with 64 bytes of 0xFF or more. In a whole sector the
// same end needs a row of 32 files of one cluster each, just there.
#define FAT_MIRROR_TORN 64

typedef struct {
    bool (*read)(void *ctx, uint32_t sector, void *buf);
    bool (*write)(void *ctx, uint32_t sector, const void *buf);
    void *ctx;
    uint32_t size;     // the bytes of a sector
    uint32_t sectors;  // the sectors of the volume
} fat_mirror_io_t;

static inline size_t fat_mirror_blank(const uint8_t *s, size_t n)
{
    size_t k = 0;
    while (k < n && s[n - 1 - k] == 0xFF) {
        k++;
    }
    return k;
}

// true = the first copy is torn and the second one is not. (Else the first copy counts, as for FatFs.)
static inline bool fat_mirror_first_torn(const uint8_t *a, const uint8_t *b, size_t n)
{
    const size_t ka = fat_mirror_blank(a, n);
    return ka >= FAT_MIRROR_TORN && ka > fat_mirror_blank(b, n);
}

// a, b: two buffers of io->size bytes. The result: the sectors that it repaired (0 = the copies are equal), or -1: no
// volume with two copies, or a fault of the flash. *lost = the repaired sectors of the first copy.
static inline int fat_mirror_repair(const fat_mirror_io_t *io, uint8_t *a, uint8_t *b, int *lost)
{
    *lost = 0;
    if (io->size < 512 || !io->read(io->ctx, 0, a) || a[510] != 0x55 || a[511] != 0xAA ||
        (a[0] != 0xEB && a[0] != 0xE9)) {
        return -1;
    }
    // (the boot sector: the bytes of a sector, the sectors before the table, the number of its copies and their size)
    const uint32_t size = a[11] | a[12] << 8, first = a[14] | a[15] << 8, len = a[22] | a[23] << 8;
    if (size != io->size || a[16] != 2 || !first || !len || first + 2 * len > io->sectors) {
        return -1;
    }
    int fixed = 0;
    for (uint32_t i = 0; i < len; i++) {
        if (!io->read(io->ctx, first + i, a) || !io->read(io->ctx, first + len + i, b)) {
            return -1;
        }
        if (!memcmp(a, b, size)) {
            continue;
        }
        const bool torn = fat_mirror_first_torn(a, b, size);
        if (!io->write(io->ctx, torn ? first + i : first + len + i, torn ? b : a)) {
            return -1;
        }
        fixed++;
        *lost += torn;
    }
    return fixed;
}
