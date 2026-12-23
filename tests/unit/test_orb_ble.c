// The unit test of the labels of ORB RADAR (apps_gos/orbradar/orb_ble.c): the name and the type guess of real advertising
// layouts (Apple Continuity, Microsoft CDP and Swift Pair, Fast Pair, Eddystone, the appearance, the service UUIDs,
// the company ids), the rank of the signs, the labels, the address texts, the WiFi types, and broken packets (no read
// past the end).
// Build and run: python tests/unit/run.py
#include <stdio.h>
#include <string.h>
#include "../../apps_gos/orbradar/orb_ble.h"

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static ob_info_t parse(const uint8_t *d, int n)
{
    ob_info_t o;
    ob_parse(d, n, &o);
    return o;
}
#define P(...) parse((const uint8_t[]){__VA_ARGS__}, (int)sizeof((const uint8_t[]){__VA_ARGS__}))

static void test_types(void)
{
    // flags, then Apple: Nearby Info (0x10) and AirPods proximity pairing (0x07): the AirPods win
    ob_info_t o = P(2, 0x01, 0x06, 12, 0xFF, 0x4C, 0x00, 0x10, 2, 0x11, 0x22, 0x07, 3, 0x01, 0x02, 0x03);
    CHECK(!strcmp(o.type, "AIRPODS") && !o.name[0]);
    o = P(8, 0xFF, 0x4C, 0x00, 0x10, 3, 0x1B, 0x1C, 0x55);
    CHECK(!strcmp(o.type, "APPLE DEVICE"));
    o = P(6, 0xFF, 0x4C, 0x00, 0x02, 0x15, 0x00);  // (an iBeacon cut short: the type is in its header)
    CHECK(!strcmp(o.type, "IBEACON"));
    o = P(5, 0xFF, 0x4C, 0x00, 0x77, 0x00);  // (an unknown Apple message: the company)
    CHECK(!strcmp(o.type, "APPLE"));
    o = P(6, 0xFF, 0x06, 0x00, 0x01, 0x09, 0x20);
    CHECK(!strcmp(o.type, "WINDOWS PC"));
    o = P(6, 0xFF, 0x06, 0x00, 0x03, 0x00, 0x80);
    CHECK(!strcmp(o.type, "SWIFT PAIR"));
    o = P(6, 0x16, 0x2C, 0xFE, 0x00, 0x01, 0x02, 5, 0xFF, 0x75, 0x00, 0x42, 0x04);  // (Fast Pair beats Samsung)
    CHECK(!strcmp(o.type, "FAST PAIR"));
    o = P(5, 0xFF, 0x75, 0x00, 0x42, 0x04);
    CHECK(!strcmp(o.type, "SAMSUNG"));
    o = P(3, 0x03, 0xAA, 0xFE, 4, 0x16, 0xAA, 0xFE, 0x10);
    CHECK(!strcmp(o.type, "EDDYSTONE"));
    o = P(3, 0x19, 0xC1, 0x00, 3, 0x03, 0x0D, 0x18);  // (appearance 0x00C1: a watch; beats the heart rate service)
    CHECK(!strcmp(o.type, "WATCH"));
    o = P(5, 0x03, 0x0F, 0x18, 0x0D, 0x18);  // (battery, heart rate)
    CHECK(!strcmp(o.type, "HEART RATE"));
    o = P(5, 0xFF, 0x34, 0x12, 0x00, 0x00);  // (an unknown company)
    CHECK(!o.type[0]);
}

static void test_names(void)
{
    // the complete name wins over the short one, in any order; a long name is cut
    ob_info_t o = P(4, 0x08, 'A', 'B', 'C', 6, 0x09, 'A', 'B', 'C', 'D', 'E');
    CHECK(!strcmp(o.name, "ABCDE"));
    o = P(6, 0x09, 'A', 'B', 'C', 'D', 'E', 4, 0x08, 'A', 'B', 'C');
    CHECK(!strcmp(o.name, "ABCDE"));
    o = P(30, 0x09, 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p', 'q', 'r', 's', 't',
          'u', 'v', 'w', 'x', 'y', 'z', '0', '1', '2');
    CHECK(strlen(o.name) == OB_NAME - 1 && !strncmp(o.name, "abcdefghijklmnopqrstuvw", OB_NAME - 1));
}

static void test_broken(void)
{
    // a length past the end, a zero length, an empty packet: no read past the end, no type
    ob_info_t o = P(9, 0xFF, 0x4C, 0x00);
    CHECK(!o.type[0] && !o.name[0]);
    o = P(0, 0x09, 'A');
    CHECK(!o.name[0]);
    ob_parse(NULL, 0, &o);
    CHECK(!o.name[0] && !o.type[0]);
    o = P(6, 0xFF, 0x4C, 0x00, 0x07, 0x40, 0x01);  // (an Apple message longer than the data: its type still counts)
    CHECK(!strcmp(o.type, "AIRPODS"));
}

static void test_labels(void)
{
    const uint8_t a[6] = {0x01, 0x02, 0x03, 0x04, 0x05, 0xAB};
    char b[32];
    ob_label("Pixel 8", "PHONE", a, b, sizeof b);
    CHECK(!strcmp(b, "Pixel 8"));
    ob_label("", "PHONE", a, b, sizeof b);
    CHECK(!strcmp(b, "PHONE"));
    ob_label("", "", a, b, sizeof b);
    CHECK(!strcmp(b, "BLE 02:01"));
    ob_addr(a, true, b);
    CHECK(!strcmp(b, "AB:05:04:03:02:01"));
    ob_addr(a, false, b);
    CHECK(!strcmp(b, "01:02:03:04:05:AB"));
    ob_wifi_type(6, 3, b, sizeof b);
    CHECK(!strcmp(b, "CH 6 WPA2"));
    ob_wifi_type(11, 0, b, sizeof b);
    CHECK(!strcmp(b, "CH 11 OPEN"));
    ob_wifi_type(1, 42, b, sizeof b);
    CHECK(!strcmp(b, "CH 1 SECURE"));
}

int main(void)
{
    test_types();
    test_names();
    test_broken();
    test_labels();
    if (s_fail) {
        printf("test_orb_ble: %d FAILED\n", s_fail);
        return 1;
    }
    printf("test_orb_ble: OK\n");
    return 0;
}
