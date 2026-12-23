# Firmware updates from your own computer

A board of a build with `CONFIG_TFN_UPDATER` (the AMOLED-1.75C) asks an update server for a new firmware and installs it
(SETUP > SYSTEM > UPDATES). The board trusts only the signature of a build, not the server or the network: plain http in
the home network is enough. `main/updater.h` tells how it works, `main/ota_sig.h` tells the form of the signature.

## Set it up (one time)

1. Make the key pair. Keep a copy of the private key: without it, a new firmware needs the USB cable.

   ```
   mkdir -p ~/.config/tfn-ota && python sdk/tools/fw_sign.py keygen ~/.config/tfn-ota/ota.pem
   ```

2. Put the public key and the address of your computer into `main/tfn_local.h` (git does not track it):

   ```c
   #pragma once
   #define TFN_OTA_PUBKEY1_BYTES 0x04, ...           // the line of keygen
   #define TFN_OTA_ENFORCE 1                         // refuse an update with no good signature
   #define TFN_UPDATE_URL "http://192.168.1.10:8791"
   ```

   Use the IP address of the computer and reserve it in the router. A `.local` name works only with a computer that
   answers the board directly (lwIP does not read the multicast answers of Avahi).

3. Give the folder `~/.local/share/tfn-updates` with a web server that knows range requests (a broken download goes on
   where it stopped). `sdk/tools/tfn-updates.service` is a systemd user unit with the httpd of busybox:

   ```
   mkdir -p ~/.local/share/tfn-updates && cp sdk/tools/tfn-updates.service ~/.config/systemd/user/
   systemctl --user enable --now tfn-updates
   ```

4. Install this first build with the USB cable or with `POST /api/ota`.

## Give out a new firmware

```
python tfn.py build am175
python tfn.py publish am175 --notes "What is new"
```

`publish` stops when the build does not have the public key of your private key: a board with such a build would take no
update after it. The folder keeps the new build and the one before.

## On the board

| Row | |
|---|---|
| CHECK NOW / INSTALL NOW | asks the server, or installs the firmware that is ready (tap two times) |
| DAILY CHECK | asks once a day by itself; a new firmware gives a notice |
| AUTO INSTALL: OFF / AT NIGHT | AT NIGHT installs at 03:10, only on the charger (or from 95 %) and with the screen off |
| FROM | the server |
| GO BACK | starts the firmware before the last update; AT NIGHT does not install the newer one again |

An install needs 30 % of battery or the charger. A new firmware that does not run goes back to the old one by itself.

A computer can do the same: `GET /api/update` gives the state; `POST /api/update?check=1`, `?install=1`, `?auto=0|1`,
`?night=0|1` and `?url=http://...` (`url=-`: the address of the build; two addresses with a `,`: the second one when the
first gives no answer).
