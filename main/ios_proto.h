#pragma once
// The packets of the three services that an iPhone gives to a bonded accessory (ios_link.c): ANCS (the notices), AMS
// (the music that plays) and CTS (the time). Pure C, no ESP-IDF call: the unit test tests/unit/test_ios_proto.c uses
// this file too. The specs: Apple "ANCS Specification" and "AMS Specification", Bluetooth "Current Time Service 1.1".
#include <stdbool.h>
#include <stdint.h>

// ---------------------------------------------------------------- ANCS
// the 128-bit UUIDs (text form, for ble_uuid_from_str())
#define ANCS_SVC_UUID "7905f431-b5ce-4e99-a40f-4b1e122d00d0"
#define ANCS_NS_UUID  "9fbf120d-6301-42d9-8c58-25e699a21dbd"  // Notification Source (notify)
#define ANCS_CP_UUID  "69d1d8f3-45e1-49a8-9821-9bbdfdaad9d9"  // Control Point (write)
#define ANCS_DS_UUID  "22eac6e9-24d6-4bb5-be44-b36ace7c7bfb"  // Data Source (notify)

// EventID of a Notification Source packet
enum {
    ANCS_EV_ADDED,
    ANCS_EV_MODIFIED,
    ANCS_EV_REMOVED
};
// EventFlags
#define ANCS_F_SILENT       0x01
#define ANCS_F_IMPORTANT    0x02
#define ANCS_F_PRE_EXISTING 0x04  // the notice was on the phone before the connection
#define ANCS_F_POSITIVE     0x08  // it has a positive action (its label: ANCS_ATTR_POS)
#define ANCS_F_NEGATIVE     0x10  // it has a negative action (its label: ANCS_ATTR_NEG)
// CategoryID (the ones that the board treats on their own)
#define ANCS_CAT_INCOMING_CALL 1
#define ANCS_CAT_MISSED_CALL   2
// CommandID of the Control Point
enum {
    ANCS_CMD_NOTIF_ATTRS,
    ANCS_CMD_APP_ATTRS,
    ANCS_CMD_ACTION
};
// ActionID of Perform Notification Action
#define ANCS_ACT_POSITIVE 0
#define ANCS_ACT_NEGATIVE 1

// one Notification Source packet (8 bytes)
typedef struct {
    uint8_t event, flags, category, count;
    uint32_t uid;
} ancs_ns_t;
bool ancs_ns_parse(const uint8_t *d, int n, ancs_ns_t *out);

// The requests of the Control Point: the length of the packet in out (0 = out too small). A notice: the app, the
// title, the message, its date and the labels of the two actions (ANCS_NOTIF_NATTR attributes); an app: its display
// name; an action on a notice.
#define ANCS_NOTIF_NATTR 6
#define ANCS_REQ_MAX     72
int ancs_req_notif(uint8_t *out, int max, uint32_t uid);
int ancs_req_app(uint8_t *out, int max, const char *app_id);
int ancs_req_action(uint8_t *out, int max, uint32_t uid, int action);

// THE DATA SOURCE: the answer to a request comes in one or more packets (the MTU); the parts join here until the
// answer is complete. ancs_ds_begin before the request; ancs_ds_feed with each packet.
#define ANCS_DS_MAX 640
typedef struct {
    uint8_t buf[ANCS_DS_MAX];
    int len;
    int cmd;    // the command of the answer that the board waits for (-1: none)
    int nattr;  // the attributes that the request asked for
} ancs_ds_t;
void ancs_ds_begin(ancs_ds_t *s, int cmd, int nattr);
// 1 = the answer is complete, 0 = more packets are needed, -1 = a bad answer (no wait any more)
int ancs_ds_feed(ancs_ds_t *s, const uint8_t *d, int n);

#define ANCS_APP_ID 64
#define ANCS_TITLE  64
#define ANCS_MSG    160
#define ANCS_LABEL  20
typedef struct {
    uint32_t uid;
    char app_id[ANCS_APP_ID];  // the bundle id ("com.apple.MobileSMS")
    char title[ANCS_TITLE];
    char message[ANCS_MSG];
    char pos[ANCS_LABEL], neg[ANCS_LABEL];  // the labels of the actions ("" = none)
    char date[16];                          // the local time of the phone: "yyyyMMddTHHmmSS" ("" = none)
} ancs_notif_t;
// the fields of a complete answer (UTF-8; a long text is cut at a whole character)
bool ancs_ds_notif(const ancs_ds_t *s, ancs_notif_t *out);
bool ancs_ds_app(const ancs_ds_t *s, char *app_id, int id_max, char *name, int name_max);

// ---------------------------------------------------------------- AMS
#define AMS_SVC_UUID "89d3502b-0f36-433a-8ef4-c502ad55f8dc"
#define AMS_RC_UUID  "9b3c81d8-57b1-4a8a-b8df-0e56f7ca51c2"  // Remote Command (write, notify)
#define AMS_EU_UUID  "2f7cabce-808d-411f-9a0c-bb92ba96c102"  // Entity Update (write, notify)

// RemoteCommandID
enum {
    AMS_CMD_PLAY,
    AMS_CMD_PAUSE,
    AMS_CMD_TOGGLE,
    AMS_CMD_NEXT,
    AMS_CMD_PREV,
    AMS_CMD_VOL_UP,
    AMS_CMD_VOL_DOWN
};
// the playback state (the first field of PlaybackInfo)
enum {
    AMS_PAUSED,
    AMS_PLAYING,
    AMS_REWINDING,
    AMS_FORWARDING
};
// the Entity Update registrations that the board writes: the player (name, playback info, volume) and the track
// (artist, album, title)
extern const uint8_t AMS_REG_PLAYER[4];
extern const uint8_t AMS_REG_TRACK[4];

typedef struct {
    char player[32];
    char artist[64];
    char album[64];
    char title[80];
    int state;   // AMS_* (-1: not known)
    int volume;  // 0..100 (-1: not known)
} ams_now_t;
void ams_reset(ams_now_t *m);
// an Entity Update packet: true when it changed a field
bool ams_apply(ams_now_t *m, const uint8_t *d, int n);

// ---------------------------------------------------------------- CTS
// the Current Time (0x2A2B: the local time of the phone) and the Local Time Information (0x2A0F: its zone)
typedef struct {
    int y, mo, d, h, mi, s;
} cts_time_t;
bool cts_parse(const uint8_t *d, int n, cts_time_t *t);
// the offset of the local time from UTC in seconds (the zone and the DST); false = the phone does not say
bool cts_lti_parse(const uint8_t *d, int n, int *offset_s);
// the local fields as seconds since 1970 (as if they were UTC); UTC = this - offset_s
int64_t cts_epoch(const cts_time_t *t);
// the Date attribute of an ANCS notice ("yyyyMMddTHHmmSS", the local time of the phone)
bool ancs_date_parse(const char *s, cts_time_t *t);

// ---------------------------------------------------------------- the pairing
// The status of a failed encryption of NimBLE (BLE_GAP_EVENT_ENC_CHANGE) in words, for the log: 13 = BLE_HS_ETIMEOUT
// (the 30 s of SMP ended: nobody tapped "Pair?" in time, or the phone never answered the Security Request), 0x200 +
// an HCI error (0x206: the phone forgot the bond), 0x300 + the SMP reason of the board, 0x400 + the one of the phone
// (0x408: "unspecified reason").
const char *ble_enc_error_text(int status);
