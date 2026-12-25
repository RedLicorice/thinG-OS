# Firmware updates

A board of a build with `CONFIG_TFN_UPDATER` (the AMOLED-1.75C and the JC3636F318) asks an update feed for a new firmware
and installs it (SETUP > SYSTEM > UPDATES). It needs only the internet: its Wi-Fi, or an iPhone with the companion app
(the board then uses the internet of the phone over Bluetooth). No computer has to be on.

The board trusts only the signature of a build, not the server or the network. `main/updater.h` tells how it works,
`main/ota_sig.h` tells the form of the signature.

## The public feed

The builds are at `https://redlicorice.github.io/thinG-OS-apps/firmware/` (the branch `gh-pages` of the repo
`thinG-OS-apps`, next to the app store). It is the default of `TFN_UPDATE_URL` (`main/tfn_defaults.h`).

| File | |
|---|---|
| `<kind>.txt` | the newest build of a kind: `ver=`, `file=`, `size=` (bytes) and `notes=`, one on each line |
| `<kind>-<version>.bin` | the signed image. The build before it stays too: a board can be in the middle of its download |

GitHub Pages keeps a file in its cache for up to 10 minutes: a new build can take that long to show.

## Set it up (one time)

1. Make the key pair. Keep a copy of the private key: without it, a new firmware needs the USB cable.

   ```
   mkdir -p ~/.config/tfn-ota && python sdk/tools/fw_sign.py keygen ~/.config/tfn-ota/ota.pem
   ```

2. Put the public key into `main/tfn_local.h` (git does not track it):

   ```c
   #pragma once
   #define TFN_OTA_PUBKEY1_BYTES 0x04, ...           // the line of keygen
   #define TFN_OTA_ENFORCE 1                         // refuse an update with no good signature
   ```

3. Install this first build with the USB cable or with `POST /api/ota`.

## Give out a new firmware

```
python tfn.py build am175
python tfn.py publish am175 --notes "What is new"
```

`publish` signs the build and pushes it to the public feed. It stops when:

- the build does not have the public key of your private key: a board with such a build would take no update after it;
- the image has private data: an address of a private network, a home folder, a private key, or a word of
  `~/.config/tfn-ota/private_words.txt` (one on each line: your name, your email, your Wi-Fi names, your passwords);
- the git identity is not a no-reply address of GitHub.

## A server of your own

`publish --dir <folder>` writes the same files into a folder, with no push. Give that folder with a web server that knows
range requests; `sdk/tools/tfn-updates.service` is a systemd user unit with the httpd of busybox for
`~/.local/share/tfn-updates`. Then set the address: `#define TFN_UPDATE_URL "http://192.168.1.10:8791"` in
`main/tfn_local.h`, or `POST /api/update?url=...` for one board. Plain http is enough, because the board checks the
signature. Use the IP address of the computer: lwIP does not read the multicast answers of Avahi for a `.local` name.

Two addresses with a `,` between them: the check takes the first one that has the list file, and an install changes to
the other one when its address gives no data.

## On the board

| Row | |
|---|---|
| CHECK NOW / INSTALL NOW | asks the server, or installs the firmware that is ready (tap two times) |
| DAILY CHECK | asks once a day by itself; a new firmware gives a notice |
| AUTO INSTALL: OFF / AT NIGHT | AT NIGHT installs at 03:10, only on the charger (or from 95 %) and with the screen off |
| FROM | the server |
| GO BACK | starts the firmware before the last update; AT NIGHT does not install the newer one again |

An install needs 30 % of battery or the charger. A broken download goes on where it stopped, for up to 3 minutes with no
data at all. A new firmware that does not run goes back to the old one by itself.

## From a program

`GET /api/update` gives the state as JSON:

| Name | |
|---|---|
| `can` | this build can install updates |
| `state` | `idle`, `checking`, `latest`, `ready`, `loading` or `failed` (`msg` tells why) |
| `ver`, `new`, `back` | the version that runs, the one on the server, the one of GO BACK |
| `size`, `done` | the bytes of the new firmware (`ready` and `loading`), and the bytes written (`loading`) |
| `notes` | what is new |
| `auto`, `night`, `checked`, `url` | the settings, the time of the last answer of the server, its address |

`POST /api/update` with `?check=1`, `?install=1`, `?auto=0|1`, `?night=0|1` or `?url=http://...` changes it. The address
goes in as it is (no percent encoding); `url=-` is the address of the build. An address that is set this way stays also
after an update.

The WebSocket `/api/update/ws` sends the same JSON as one text frame: when it opens, at each change of the state, and at
each whole per cent of an install. It takes no commands. Open it before the install: the install runs in the task of the
web server, so a connection that comes during it gets no answer until its end. At most 3 of these sockets are open at one
time. At the end the board restarts and the socket closes: connect again and read `ver`.
