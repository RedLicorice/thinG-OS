# GATT ECHO: the own Bluetooth service of an app

The board app of a phone app: app.json `"gatt"` gives the app its own Bluetooth LE service (`tfn/gatt.h`), with no
pairing (`"open": true`). A computer or a phone connects to it, subscribes to `tx` and writes to `rx`:

| Write to rx | The board sends on tx |
| --- | --- |
| bytes that do not start with `!` | the same bytes (an echo) |
| `!i` | `mtu=<n> rssi=<dBm>` |
| `!s<ms>` | packets of MTU - 3 bytes as fast as the radio takes them, for `<ms>` ms, then `!end <packets> <bytes> <full>` |
| `!r<ms>,<bytes a second>` | the same at that rate (MINERVA streams its voice at 32000) |

Each packet of a stream starts with its sequence number (4 bytes, little endian): the phone sees a lost packet.

## Build and test

The service works on the boards with `CONFIG_TFN_APP_GATT` (the AMOLED-1.75C, `am175`). In the developer mode:

```
python <sdk>/tools/tfn_app.py build sdk/examples/gattecho --kinds am175 --push <board ip> --open
```

`gatt_test.py` is the phone: a computer with Bluetooth LE ([bleak](https://github.com/hbldh/bleak)) finds the board by
the UUID of the service, and checks the echo, the MTU and the speed of a stream:

```
uv run --with bleak python sdk/examples/gattecho/gatt_test.py --seconds 5
```
