// The values of a build that the person who runs a set of boards chooses: the key of the app store and the network
// defaults.
//
// A build reads main/tfn_local.h first, when that file exists (git does not track it; main/tfn_local.example.h shows
// the form). It can define each value below for a private setup. A build with no tfn_local.h uses the public defaults
// of this file.
//
// Then it reads main/tfn_release_keys.h, when that file exists: the public keys of a public release build
// (.github/workflows/release.yml writes it with sdk/tools/release_cfg.py; git does not track it). A value of
// tfn_local.h stays: the release file defines only the values that are not defined.
#pragma once

#if defined(__has_include)
#if __has_include("tfn_local.h")
#include "tfn_local.h"
#endif
#if __has_include("tfn_release_keys.h")
#include "tfn_release_keys.h"
#endif
#endif

// The public key of the app store: an uncompressed P-256 point (65 byte values, the first one 0x04). The private key
// stays with the store. The default is the key of the store of thinG OS (TFN_STATIC_STORE_URL; key ID db7248674ae7ec99).
// With no key (0), the check of each signature fails, so the board installs no signed app.
#ifndef TFN_STORE_PUBKEY_BYTES
#define TFN_STORE_PUBKEY_BYTES                                                                                         \
    0x04, 0xec, 0xbc, 0x3b, 0xae, 0x99, 0x76, 0x48, 0xd9, 0x87, 0xea, 0xf8, 0x3d, 0xee, 0xfc, 0x06, 0xf4, 0xf9, 0xc9,  \
            0x65, 0x43, 0x2d, 0x49, 0x85, 0x12, 0x41, 0xc4, 0xcb, 0xbd, 0x34, 0xae, 0x3b, 0x07, 0xc6, 0x2d, 0x17,      \
            0xa4, 0x1c, 0x6b, 0x12, 0xea, 0x62, 0x64, 0x63, 0x0c, 0x57, 0x88, 0x0b, 0x50, 0x98, 0x7f, 0x5b, 0x55,      \
            0xcb, 0x69, 0xaa, 0xbd, 0xb3, 0x84, 0x81, 0x5b, 0x48, 0x08, 0x20, 0x6d
#endif
// A second built-in key of the app store (the same form): room for a new store key. With no key (all zeros), only key
// 1 and the keys that the board owner adds (SETUP > TRUSTED PUBLISHERS, main/tfn_pub.h) count.
#ifndef TFN_STORE_PUBKEY2_BYTES
#define TFN_STORE_PUBKEY2_BYTES 0
#endif

// The address of the static store (main/tfn_sstore.h): a web host that keeps the signed index.json, index.sig and
// the app files of sdk/tools/store_index.py. A board with no manager uses it (the store source AUTO), and the board
// owner can set another address. HTTPS only.
#ifndef TFN_STATIC_STORE_URL
#define TFN_STATIC_STORE_URL "https://redlicorice.github.io/thinG-OS-apps/store/"
#endif
// The store source of a board with no setting (main/tfn_sstore.h): 0 = AUTO (the manager when the board knows one,
// else the static store), 1 = MGR (the manager only: the board never asks the static store), 2 = STATIC.
#ifndef TFN_STORE_SOURCE_DEFAULT
#define TFN_STORE_SOURCE_DEFAULT 0
#endif

// The public keys of the signed firmware updates (main/ota.c, ota_sig.h): up to 4 uncompressed P-256 points, 65 byte
// values each (the first one 0x04). Slot 1 = the release key, slot 2 = the backup key, slots 3 and 4 = room for a key
// change. A slot with 0 holds no key. With no key, the board reports each update as "sig_key" (no trusted key). A
// build in CONFIG_TFN_OTA_SIG_ENFORCE with no key stops with an error (main/ota.c).
// sdk/tools/fw_sign.py keygen writes these lines for a new key.
// TFN_OTA_ENFORCE 1: this build takes only a signed update (as CONFIG_TFN_OTA_SIG_ENFORCE; a private setup with its own
// key). TFN_UPDATE_URL: the address of the update server of this build (main/updater.h), "" = none; two addresses with
// a ',' between them: the second one when the first gives no answer. The default is the public feed of thinG OS (docs/
// updates.md): it works wherever the board is online, also over the iPhone.
#ifndef TFN_OTA_ENFORCE
#define TFN_OTA_ENFORCE 0
#endif
#ifndef TFN_UPDATE_URL
#define TFN_UPDATE_URL "https://redlicorice.github.io/thinG-OS-apps/firmware"
#endif
#ifndef TFN_OTA_PUBKEY1_BYTES
#define TFN_OTA_PUBKEY1_BYTES 0
#endif
#ifndef TFN_OTA_PUBKEY2_BYTES
#define TFN_OTA_PUBKEY2_BYTES 0
#endif
#ifndef TFN_OTA_PUBKEY3_BYTES
#define TFN_OTA_PUBKEY3_BYTES 0
#endif
#ifndef TFN_OTA_PUBKEY4_BYTES
#define TFN_OTA_PUBKEY4_BYTES 0
#endif

// The tunnel address of the VPN hub, when the VPN settings of the board have none.
#ifndef TFN_VPN_HUB_IP
#define TFN_VPN_HUB_IP "10.0.0.1"
#endif

// The addresses of the CHAT assistant gateway: the board tries the first one, then the second one (for example in
// the VPN). Empty: the user sets them on the CHAT page of the board web.
#ifndef CHAT_URL_DEFAULT
#define CHAT_URL_DEFAULT ""
#endif
#ifndef CHAT_URL2_DEFAULT
#define CHAT_URL2_DEFAULT ""
#endif

// An example tunnel address of a board (only the placeholder text of the web pages).
#ifndef TFN_VPN_BOARD_IP_EXAMPLE
#define TFN_VPN_BOARD_IP_EXAMPLE "10.0.0.11"
#endif
