# The user guide of thinG OS

This guide tells how to use a board with thinG OS: the first start, SETUP, the settings panel, the notices, FILES, the
STORE, the web page of the board, friends and the games for 2 boards, and the hotspot.

The names on the screen are in capitals in this guide (for example SETUP > WIFI). A "tap" is a short touch. A "hold"
is a touch that stays on the glass. The board kinds and their keys are in the [board guide](board_guide.md).

## 1. The first start

1. Install thinG OS on the board by USB (see "Build, flash and test" in the main `README.md`).
2. The board starts and shows the menu. The groups of the menu are GAMES, UTIL and SETTINGS.
3. The board has no WiFi network yet. So the hotspot starts for 2 minutes (section 9): a phone can open the web page
   of the board at once.
4. Open SETUP > WIFI and join your network (section 2.1). The board saves the network and joins it at each start.
5. Open SETUP > FRIENDS and give the board a name (section 8). The factory name is "G-OS xxxx": xxxx is the end of the
   MAC address of the board, in hexadecimal.

The keys:
- **PWR** (or the strip at the left side of a system page): a short push goes back to the menu. On the boards with a
  power key, a hold of 2 s turns the board off. On the AMOLED-1.75C a hold of PWR does nothing (only after 10 s the
  power chip stops the board: the last escape when the board does not answer).
- **BOOT** (the 3.49): some games use it. In the settings panel, a push of BOOT is RESUME.
- **BOOT** (the AMOLED-1.75C): a short push is the same as PWR. A hold shows POWER OFF with a countdown; let go after 2 s
  (the screen says RELEASE NOW) and the board turns off; let go before that to cancel. In an app that uses BOOT as its key, BOOT is the key of the app.
- **The wheel** (the SenseCAP Watcher): a turn moves, a push selects, a hold opens the settings panel.
  The JC3636F318 has a wheel with no push: a turn moves (from the watch face it opens the menu), a tap opens, a swipe from
  the left edge goes back, a swipe up from the bottom edge goes to the watch face, and a pull from the top opens the
  settings panel, where a turn sets the volume (on NOW PLAYING, of the phone or the computer: section 10.3). SETUP > DISPLAY > ORIENTATION turns its picture in steps of 90 degrees
  (it has no motion sensor).
- **The ring of lights** (the JC3636F318): a light follows each step of the knob, the volume shows as an arc from the top
  (over 100 a second arc in red), a notice breathes three times, and an alarm pulses. A weak glow stays while the screen is
  on. SETUP > DISPLAY has RING LIGHT and RING GLOW.
- **The battery of the JC3636F318**: on USB the board cannot measure the cell, so the percent is an estimate: the last
  charge on the battery plus the time on the charger. Without USB it comes from the voltage of the cell. The board
  calibrates itself while you use it: it learns the voltage of your full cell, the voltage where it turns off, and the
  speed of the charger. With no battery in the board, the battery icon goes away after the first time that you pull the
  plug (10 minutes or more after the start). The charger works alone and charges to 100 %, so the board has no CHARGE
  LIMIT.
- **The JC3636F318 on a charger** stays awake also with the screen off, so your computer reaches it at once. On the battery
  it sleeps between the messages of the network, and its Bluetooth stops 30 s after the screen goes off (section 10.1).

The safe mode: hold BOOT while the board starts. Then no installed app loads until the next start. Use it when an
installed app stops the board at each start. On a round panel the menu then starts with the tile SAFE MODE: a tap on it
restarts the board with your apps (they are only hidden, not deleted).

### 1.1 The watch face (the AMOLED-1.75C)

The board starts and wakes with the watch face. It is the home screen:

| Gesture | What it does |
|---|---|
| A swipe to the right | The notices. A tap on one opens its page: the text, its buttons, OPEN for an app of the board. A swipe of a notice to the right removes it; a swipe to the left goes back to the face |
| A swipe to the left | The menu. A swipe to the right at its first item goes back to the face |
| A long press, then a swipe | The other faces: DIGITAL, RETRO LCD, CHRONOGRAPH, COMPUTER (the load of your computer, section 10.3). A tap takes a face. The key under it opens its settings: the colour, the icons, the hours, the seconds, the next alarm, the line at the bottom |
| A pull from the top | The drawer (below) |
| PWR | On the face: the screen off. In an app, the menu or the notices: back to the face |

In each app and in SETUP, two swipes that start at the edge of the screen (a pill at the edge gets gold when a lift acts;
a finger that goes back to the edge stops the swipe). A swipe that starts elsewhere is the app's:

| Gesture | What it does |
|---|---|
| From the left edge to the right | BACK, as PWR: one level up in SETUP, else out of the app |
| From the bottom edge up | HOME: the watch face (also from the menu) |

TOUCH LAB and a TENNIS match of two players on one board keep the edges.

**The drawer** is the settings panel (section 3) of this board: a pull down from the top edge, over each app and the
watch face. It opens at its controls:

- the left rim is BRIGHTNESS, the right rim is VOLUME: move a finger along the rim, or tap it;
- WIFI, IPHONE (the iPhone link), NOTIFY (the sound of the notices) and SOUND (all sounds) go on and off with a tap;
- SETTINGS (opens SETUP) and MENU (opens the app menu).

A swipe to the right brings the notices. A swipe to the left brings NOW PLAYING: the track (the rim is its time), the
keys and the volume of the iPhone, of a music app of the board or of a computer. A swipe down there, or a tap on the name
at the top, opens the list of these sources (section 10.3); a tap takes one. An app with items of its own (a game:
RESTART, THE TITLE, ZOOM) has them on one more page, after NOW PLAYING. A swipe up closes the drawer (in the notices, start at the bottom); so does PWR.

The icons on the face: the notices that are not read, the iPhone link, the WiFi and the battery. CLOCK has the world clock,
the alarms, the timers and the stopwatch (the hands of CHRONOGRAPH show it). This board has no STANDBY.

## 2. SETUP

SETUP (in the group SETTINGS) opens on its categories: DISPLAY, SOUND, CONNECT, CLOCK, NOTIFICATIONS, POWER & KEYS,
SENSORS and SYSTEM. On a round board they are a carousel, as the round menu: swipe to move, tap the middle tile (or push the
wheel) to open. On the other boards they are rows of a list. A category opens the list of its rows (NOTIFICATIONS
opens its page at once). Drag the list up or down to scroll. A short drag moves one row. On a round board the list
uses the whole circle and the row in the middle is the focus of the wheel.

BACK goes up one level (a page to its category, a category to the categories, the categories to the menu): the PWR
key, a swipe to the right on a category list, the strip at the left (a board with no round panel), a double knock
(section 2.2) or, on the Watcher, a hold of the wheel.

| Category | Rows |
| --- | --- |
| DISPLAY | BRIGHTNESS, THEME, AUTO ROTATE, ROTATE, RING LIGHT, RING GLOW, SCREEN SLEEP, STANDBY |
| SOUND | VOLUME, SOUND, UI SOUNDS, VIBRATION, TOUCH VIBRATION, SOUND TO USB |
| CONNECT | WIFI, HOTSPOT, WEB PAGE, WEB PASSWORD, IPHONE, PAIR IPHONE or FORGET IPHONE, FRIENDS, POOL |
| CLOCK | TIME, DATE, TIME ZONE, AUTO DST, 24-HOUR, WATCH FACE |
| NOTIFICATIONS | the page of the notices (section 4) |
| POWER & KEYS | POWER OFF, DEEP IDLE (on the battery under 80 %, with the screen off, the WiFi stops and looks for news each 10, 30 or 60 s; it is OFF on the JC3636F318, so that your computer always reaches it), WAKE ON MOVE, SCREEN KEY |
| SENSORS | KNOB SPEED, DIAL GESTURES, TILT TEST, TILT SCALE, TILT CALIBRATE, TOUCH TEST |
| SYSTEM | APP LANGUAGE, DEVELOPER MODE, STORE SOURCE, TRUSTED PUBLISHERS, TEMPERATURE, FREE MEMORY, ABOUT |

| Row | What it does |
| --- | --- |
| VOLUME, BRIGHTNESS | A drag on the row sets the value. 100 is the full volume of the codec; 101 to 125 is a boost |
| SOUND | All sound and music on or off |
| UI SOUNDS | The ticks and clicks of the menus |
| SOUND OUT, SOUND TO USB | Where the sound goes: the speaker, a computer by USB ("G-OS SOUND"), or USB-C headphones (on the boards with a USB host) |
| AUTO ROTATE | The picture turns with the board |
| KNOB SPEED | The clicks of the knob for one step of the menus, the lists and the volume: 3 CLICKS, 2 CLICKS, 1 CLICK (the default), or X2 and X3 steps for each click (only the JC3636F318) |
| RING LIGHT | The light of the ring around the base: OFF, LIGHT, NORMAL or STRONG (only the JC3636F318) |
| RING GLOW | The weak light of the ring while the screen is on |
| APP LANGUAGE | ENGLISH or HEBREW for the apps that have both |
| THEME | The look of the system screens: CLASSIC, AMOLED NERO (glass on true black, the faces Lato and JetBrains Mono) or LCD NIGHT (soft grey-green on near black, a clock of LCD segments: easy on the eyes in the dark). A tap changes it at once. Only on the boards with the option `CONFIG_TFN_THEMES` (the AMOLED-1.75C; the JC3636F318, which starts with LCD NIGHT) |
| SCREEN SLEEP | The time before the screen goes off |
| TIME, DATE | The time and the date now, and where they come from. SET: keys up and down, then SET (a long press on a key: 10 steps). Use it with no network: the time of the network replaces it when the board is online |
| TIME ZONE | The city of the board (the cities of the world clock of CLOCK). It is the one zone of the board: CLOCK, the alarms, the menus and STANDBY use it, and the home city of CLOCK is the same city |
| AUTO DST | ON (the default): the summer time by the rules of the zone. OFF: the standard time of the zone all year |
| 24-HOUR | 14:05 or 2:05 PM in CLOCK and STANDBY |
| WATCH FACE | The face of CLOCK on a round board: RETRO LCD, CHRONOGRAPH or DIGITAL (only a round board) |
| POWER OFF | The time in standby on the battery before the board turns off |
| WAKE ON MOVE | A move of the board lights the screen, or only a touch or a key |
| SCREEN KEY | ON: BOOT turns the screen off and on, and PWR at the top of the menu turns the screen off (ON by default on the AMOLED-1.75C) |
| WIFI | The WiFi networks (section 2.1) |
| HOTSPOT | The own WiFi network of the board (section 9) |
| WEB PAGE | The address of the web page of the board, and QR CODE |
| WEB PASSWORD | The password of the web page (section 7.1) |
| FRIENDS | The name of the board and its friends (section 8) |
| POOL | The pool of the board: JOIN with the 6 digits, LEAVE, the members (section 8.3) |
| NOTIFICATIONS | The rules of the notices (section 4) |
| IPHONE | ON: the iPhone link (section 10.1; only a board with it, ON by default on the AMOLED-1.75C) |
| PAIR IPHONE | With no iPhone paired: a tap lets a new iPhone pair for 2 minutes (section 10.1) |
| FORGET IPHONE | Two taps: the board forgets the paired iPhone (on the iPhone: Forget This Device) |
| TILT TEST, TILT CALIBRATE, TILT SCALE | The check and the calibration of the motion sensor |
| TOUCH TEST | A test of the touch panel |
| DIAL GESTURES | OFF, LOW, NORMAL or HIGH: the board as its own wheel (section 2.2; only a board with the option `CONFIG_TFN_DIAL`, NORMAL by default on the AMOLED-1.75C) |
| DEVELOPER MODE | App packages with no signature can run (for the developers of apps). ON asks first: tap TURN ON with your finger |
| TEMPERATURE, FREE MEMORY | The temperature of the chip, and the free internal RAM and PSRAM |
| ABOUT | The version of the firmware |

Some rows are only on the boards that have the part (for example the USB headphones).

### 2.1 WIFI

1. Open SETUP > WIFI, then tap SCAN.
2. Tap a network. For an open network, the board asks "JOIN <name>?".
3. Type the password on the keyboard, then tap OK.

The board saves a network only when it gets an address. So a wrong password does not remove the network that you
saved before. The board keeps up to 10 networks, the last one in use first. FORGET removes the network in use.

The keyboard: a finger on a key lights it. After 0.2 s a big copy of the key shows above it. You can slide the finger
to another key. The key under the finger when you lift it is the key that the board types.

### 2.2 DIAL GESTURES

On a board with a motion sensor and no wheel (the AMOLED-1.75C), the board itself is a wheel in the menu, in SETUP and
in the apps that use the wheel, while the screen is on:

- **Twist** the board about the middle of its screen, as a dial: one step for each 18 degrees (NORMAL; 24 LOW, 14
  HIGH). Clockwise goes forward (down a list, right in the menu). The picture does not turn while you twist, and for
  1 s after the last step.
- **Knock** once on the case (not on the glass): open, or push (the row in the middle of a SETUP list; VOLUME and
  BRIGHTNESS: then the twist sets the value, and a knock ends it).
- **Knock twice** fast: BACK.

A knock comes 0.45 s after it (the board waits for a second knock). A touch on the glass, a twist, a walk or a shake is
no knock. The USB console tells each step and knock (the tag `dial`); `dial stats` counts them, and `imu trace 10`
records the motion sensor for 10 s (a trace for `tests/unit/vectors/`).

## 3. The settings panel

The settings panel is on top of each app.

- **To open it:** pull down from the middle of the top edge. A small white bar (the grip) shows there for 4 s when an
  app opens. On the Watcher, you can also hold the wheel button.
- **The controls:** VOLUME and BRIGHTNESS (drag on the row), MUTE, RESUME, and MENU. MENU goes back to the menu only
  after a still hold of 0.6 s, so that a thumb that misses a slider does not end the game. In the menu, this button is
  SETUP.
- **The items of the app:** many apps put their options into the panel as chips (for example the level or the sound
  of a game). The chip LANGUAGE changes the language of the app.
- **The chip NOTICES** opens the notice center (section 4).
- **To close it:** tap RESUME, tap the game under the panel, or swipe up on the panel.

While the panel shows, most apps stop, and their clock stops too. The apps that must go on (a timer, a music tool, a
call, a game with a second board) run under the panel.

## 4. The notices

A notice comes from the system (for example a new firmware or an update of an app), from an app with the permission
"notify", or from a manager.

- **The banner:** a notice drops from the top for 4 s. A tap on it opens the app at the item of the notice. A swipe up
  puts it away (the notice stays in the list).
- **The center:** the chip NOTICES of the settings panel shows all notices on one page. A tap opens a notice. A swipe
  of a row to the side removes it. CLEAR ALL removes all of them (tap again to agree).
- **The badge:** the icon of an app in the menu shows the count of its unread notices.
- **SETUP > NOTIFICATIONS:** ALL ON or OFF, DO NOT DISTURB, IN GAMES, the background checks of the apps (every 5, 10,
  15 or 30 minutes, or OFF), the background services of the apps (a row "<APP> SERVICE" for each one: RUNS or
  STOPPED), and for each app: ON, LIST ONLY or OFF, WAKE (light the screen) and SOUND.
- **DO NOT DISTURB as a window** (`CONFIG_TFN_NOTIFY_FILTER`, the AMOLED-1.75C): DO NOT DISTURB is ON or OFF, and the
  rows QUIET FROM and QUIET UNTIL set its start and its end (a tap on the time: one hour later; -15 MIN, +15 MIN). The
  window can cross midnight. A board that had the preset 22:00 - 08:00 keeps that window.
- **A filter for each iPhone app** (`CONFIG_TFN_NOTIFY_FILTER`): the board keeps the last 32 apps of the paired
  iPhone that sent notices; an app comes into the list with its first notice, ON. SETUP > NOTIFICATIONS > IPHONE APPS
  has a row for each one: a tap on its choice goes from ON to LIST ONLY to OFF, and REMOVE (two taps) takes it out of
  the list. A removed app comes back with its next notice, ON again. The web has the same list (`/api/notify/apps`,
  `sdk/docs/tools.md`).
- **A background service:** an app with the permission "service" (for example HOME FRONT) watches for an event also
  while another app is open and with the screen off. At an event it lights the screen, plays the alert sound and opens
  its app. A running service keeps the WiFi on, so the battery lasts a shorter time. Tap its row in SETUP >
  NOTIFICATIONS to stop it.

There is no banner in DO NOT DISTURB, in a game (unless IN GAMES is on), or when the app of the notice is open. With the
screen off, the notice waits.

## 5. FILES

FILES (in the group UTIL) shows the files of the SD card (CARD, `/sdcard`) and of the flash of the board (BOARD,
`/data`).

- **The home page:** two tiles, CARD and BOARD, each with its size and its free space.
- **The list:** folders first, then files. A tap on the path line (or on UP) goes up one folder. A tap opens a folder,
  a text file, a JPEG picture, or an app package (a folder with `manifest.txt` and `app.elf`: INSTALL).
- **A hold on an entry:** OPEN, INFO, RENAME, DELETE, COPY TO BOARD or COPY TO CARD. DELETE asks a question first.
- **MORE:** NEW FOLDER, LOOK AGAIN, CARD TOOLS (the size of the card, FORMAT).
- **Locked:** the folder `apps` at the root of BOARD and CARD (the menu and the STORE manage it), and each name that
  starts with a dot. You can only open them and read their INFO.

A copy, a delete and an install are jobs with a progress bar and STOP.

## 6. The STORE

The STORE gets apps from a manager on your network. A board with no manager gets them from the static store: a
web site with a signed list of the apps and the app files (the default is the store of thinG OS, the GitHub page of
[thinG-OS-apps](https://github.com/RedLicorice/thinG-OS-apps): `TFN_STATIC_STORE_URL` in `main/tfn_defaults.h`). A
trusted store key must sign the list (section 6.2).

- **The tabs:** FOR YOU (the recommended apps that are not on the board), GAMES, UTIL, UPDATES (the installed apps that
  have a newer version), INSTALLED. A tap on the tab name, or a swipe up or down, goes to the next tab. A swipe left or
  right moves in the row.
- **The app page:** a tap on the app in the middle of the row opens its page: the description (in English or Hebrew),
  the size, the version and the permissions.
- **The buttons:** INSTALL TO BOARD, INSTALL TO CARD, UPDATE, OPEN, REMOVE.
- **The permissions:** before the install of an app that can do more than draw and play sounds, the STORE shows what
  it can do (for example "IT CAN USE THE PINS OF THE BOARD"). You must tap INSTALL. An update that adds a permission
  asks again.

To remove an installed app from the menu, hold its icon and choose REMOVE. Its saved scores and settings stay.

The board accepts an app only with the signature of the store key of its firmware, or in the developer mode. An app
for another board kind, or for a newer firmware, does not install.

### 6.1 With no manager

You can install an app package in these ways:
- copy the package folder to the SD card on a computer, then open it in FILES and tap INSTALL;
- the web page of the board, `http://<board address>/apps`;
- the SDK tool: `python sdk/tools/mk_app.py <app> --push <board address>` (see `sdk/README.md`).

### 6.2 The source of the STORE

SETUP > STORE SOURCE shows the source now (for example "AUTO, NOW FROM THE MANAGER"). A tap on its button goes to
the next source: AUTO, MANAGER, STATIC. The address of the static store does not change. In a protected build, it
needs the admin access.

The console of the board (USB) has the same setting and the address:
- `apps src` shows the source: AUTO (the default: the manager when the board knows one, else the static store), MGR
  (the manager only) or STATIC (the static store only), and the address of the static store.
- `apps src static https://<host>/<folder>/` sets the static store of another site (HTTPS only). `apps src auto`
  sets the default source and the default address.

The board reads `index.json` and `index.sig` of the static store (`sdk/tools/store_index.py` makes them). It uses the
list only when a store key of the board signed it: a built-in key of the firmware, or a key with the flag STORE in
SETUP > TRUSTED PUBLISHERS. Then it checks the size and the SHA-256 of each downloaded file, and the install checks
the signature of the app as for the manager.

## 7. The web page of the board

When the board is on your WiFi network, open `http://<board address>/` in a browser on the same network. SETUP > WEB
PAGE shows the address and a QR code.

| Page | What it does |
| --- | --- |
| `/` | The exports of the music apps (play, WAV, MIDI, MP3, delete) and the upload of MIDI songs |
| `/apps` | The installed apps: install a package, remove an app, connect your agents to PING, the developer mode |
| `/files` | The files of the board and of the SD card |
| `/pad` | The profiles and the Bluetooth name of the gamepad |
| `/walkie` | talk with the board from the browser, and the state of TALKIE |
| `/login`, `/logout` | The web password (section 7.1) |

The extras add more pages when they are in the firmware (for example `/ha` for Home Assistant and `/cam` for the web
camera).

### 7.1 The web password

The web page has no password by default: each device on your WiFi network can open it and change the board. Set a
password:

1. Open SETUP > WEB PASSWORD.
2. Type a password of 4 to 63 characters, then tap OK. An empty text removes the password.

With a password, each page and each API call needs it. A browser goes to `/login` (a session cookie). A script sends
HTTP Basic with an empty user name (`curl -u :<password> ...`). After 5 wrong passwords from one address, the board
waits 30 s, and the wait doubles at each next wrong password (15 minutes at most).

If you forget the password, use the USB console: `webpass off` (or `webpass set <password>`).

## 8. Friends and the games for 2 boards

### 8.1 Friends

Two boards learn each other one time. Then the games for 2 boards and TALKIE pair at once when a friend is near.

1. Open SETUP > FRIENDS on both boards.
2. Tap LEARN A FRIEND on both boards. Each board adds the other one.

Or: in the lobby of a game, a board that is not a friend shows an ADD badge. Tap it on both boards.

SETUP > FRIENDS also has CHANGE NAME (the name that the other boards show) and the list of the friends (up to 16). A
tap on a friend removes it (the board asks first).

### 8.2 The games for 2 boards

Many games have a mode 2 BOARDS (for example PONG, FIGHT, TENNIS, CHESS, SEA BATTLE).

- **Near you:** the boards use ESP-NOW (radio packets between the boards). Both boards must be on the same WiFi
  channel: connect both boards to the same WiFi network. A board with no WiFi network looks on each channel.
- **On the same WiFi network:** the boards find each other with UDP beacons, also out of the radio range.
- **The lobby:** each board sends a HELLO. The faster board is the HOST: it runs the game. The other board sends its
  inputs and shows the state of the HOST.
- **An invite:** when you wait in a lobby, a friend on the same network who has not got the game open gets the notice
  "<name> WANTS TO PLAY WITH YOU". A tap on it opens the game.
- **The end:** the game ends when an app closes, or after 3 s with no packet from the other board.

### 8.3 Pools

A pool is a group of boards that trust each other (for example the boards of one home). The boards of a pool find
each other and play; a board of another pool cannot see them. SETUP > POOL shows the pool, its members and the role
of the board.

1. Tap JOIN. The board waits for a manager for 10 minutes.
2. The manager adds the board. The board and the manager show the same 6 digits.
3. Tap ALLOW only when the digits are the same. Else tap NO.

LEAVE takes the board out of its pool. The details: [pools.md](pools.md).

### 8.4 A pool with a computer

The pool manager `poolmgr` keeps the pool of your boards from one computer (Windows, macOS, Linux or a Raspberry Pi)
with Python 3. It makes the pool and its keys, adopts each board with the 6 digits, makes the members friends, updates
their firmware one board at a time, gives them a store on your network, and keeps an encrypted backup. Get it as
`tfn-poolmgr-<version>.zip` of a release (or the folder `poolmgr/` of the repo). The start:

1. On the computer: `python poolmgr/poolmgr.py init "OUR HOME"`.
2. On each board: SETUP > POOL > JOIN. A board with a web password keeps it: `poolmgr` asks for it at the JOIN. A
   board with no web password gets a random one (`poolmgr webpass show <board>` prints it).
3. On the computer: `python poolmgr/poolmgr.py adopt --all`. Compare the 6 digits, then tap ALLOW on each board.

The full guide: [poolmgr.md](poolmgr.md).

## 9. The hotspot

When the saved WiFi does not answer, the board tries again after 2, 4, 8, 16 and 32 s, and then each minute. A board that
hears its router badly often sits in radio noise: see "WiFi that comes and goes" at the end of this section.

With no WiFi network, the board can make its own open WiFi network. Its name is "G-OS-xxxx" (xxxx is the end of the MAC
address of the board). Join it with a phone, then open `http://192.168.4.1/`.

SETUP > HOTSPOT has three modes:
- **AUTO** (the default): the hotspot starts when no WiFi network is saved, or when the connection fails, one time
  after each start, for 2 minutes. A phone on it keeps it on. It stops 2 minutes after the last phone leaves, or when
  the WiFi connects.
- **OFF:** only the button START starts it (until the next start).
- **ON:** the hotspot is always on, also with a WiFi connection.

SETUP > WEB PAGE > QR CODE shows two codes for the camera of a phone: one joins the hotspot, one opens the page.

The hotspot has no password now: each person near the board can open the web page while the hotspot is on. Set a web
password ([security.md](security.md)).

**WiFi that comes and goes.** The board uses the 2.4 GHz band, which it shares with Bluetooth, wireless mice and
controllers, and the noise of USB 3 disks and hubs. Such noise can break the messages of a router that is near and strong.
Then put the board at some distance from the computer and its USB 3 devices.

## 10. Bluetooth and USB

- **GAMEPAD** makes the board a Bluetooth gamepad for a computer or a phone. Its Bluetooth name is "G-OS PAD" (change
  it on the page `/pad` or in BT KEYS > DEVICE NAME).
- **BLE MIDI:** the MIDI apps show the board as "G-OS MIDI" on Bluetooth.
- **USB:** on a computer, the board can be a USB sound input ("G-OS SOUND", SETUP > SOUND TO USB) or a USB MIDI device
  ("G-OS MIDI").

### 10.1 The iPhone link

A board with the iPhone link (the AMOLED-1.75C, the JC3636F318) pairs with an iPhone with no app on the phone. On the
board: SETUP > CONNECT > PAIR IPHONE. Then on the iPhone: Settings > Bluetooth, tap the name of the board (the row shows
it), then PAIR.
The link then works in the background, in each app and with the screen off. (The JC3636F318 on its battery stops it 30 s
after the screen goes off, because the Bluetooth of its chip empties the battery in 5 hours. The link comes back with the
screen or the charger, and the new notices come then. The Bluetooth services of the apps, such as MINERVA, do the same.)

- the notices of the iPhone come to the notices of the board; a notice that goes from the iPhone goes
  from the board; a call and a notice with actions get their buttons (ANSWER / DECLINE);
- NOW PLAYING of the drawer shows the music of the iPhone and has its keys (section 10.3);
- the time of the iPhone sets the clock of the board when the board has no time from the network.
- **CAMERA REMOTE** is the shutter button of the iPhone: open the Camera app on the iPhone, then tap the big button on
  the board or press BOOT. TIMER waits 3 or 10 s first. In VIDEO the same press starts and stops the video. The board
  sends the volume-up key, so with the Camera app closed a press makes the iPhone louder. The board shows no picture.

While GAMEPAD, BT KEYS or a MIDI app has Bluetooth, the iPhone waits (the board is no keyboard for the iPhone). SETUP >
IPHONE turns the link off (the Bluetooth radio then stops); FORGET IPHONE removes the pairing.

### 10.2 BLE NET: the network over the iPhone link

A board with BLE NET (the option `CONFIG_TFN_BLE_NET`, on for the AMOLED-1.75C and the knob) gets a network connection through the
companion app of the paired iPhone, over the same Bluetooth link:

- the board is `10.77.0.2`, the iPhone `10.77.0.1` (the gateway and the DNS server); the apps of the board use it as
  any network (the store, the weather, the clock, MINERVA);
- it is the route to the internet only while the WiFi of the board has no address; with the WiFi up, the iPhone still
  reaches the board over it;
- the web pages of the board answer on `http://10.77.0.2/`, behind the same web password as on the WiFi;
- only the paired iPhone (the iPhone link above) may use it, always on an encrypted link;
- while data flows, or while the app is on the screen of the iPhone, the link runs at its fastest speed (about 20 KB/s);
  5 s after the last packet it goes back to the interval that saves the battery;
- while the board is online this way, it looks for its saved WiFi less and less often (at last each 10 minutes) and AUTO
  starts no hotspot.

The console command `ble net` shows its state, and `ble net get http://host/path` loads a page through the routes of
the board. The format of the link is in `main/ble_net_wire.h` (the companion app follows the same text).

### 10.3 NOW PLAYING: the iPhone, the board, a computer

NOW PLAYING is a page of the drawer (a pull down from the top edge, then a swipe to the left; a board with the drawer, as
the AMOLED-1.75C). Its sources:

- the paired iPhone;
- THIS WATCH: the open app, when it makes music (RING SEQUENCER, STUDIO). An app gives it with `media_local()`
  (`main/tfn/media.h`);
- each computer that runs the media agent, 4 at most. The - and + keys then change the volume of the computer.

The board keeps your choice. While that source is away, the page shows the one that plays.

**The knob** (the JC3636F318): on this page a turn works on the source that shows, not on the board. A switch in place of
the - and + keys tells what it does: VOL (the volume of the phone or of the computer) or TRACK (the place in the track:
5 s for each click, more in a track over 10 minutes; an iPhone skips by the step of its player). TRACK is dim while the
source has no place to go to, as a live stream; the knob is then the volume. On CONTROLS, and with THIS WATCH, a turn is
the volume of the board.

**The media agent** is `sdk/tools/media_agent.py` for a Linux desktop with PipeWire or PulseAudio, and [uv](https://docs.astral.sh/uv/).
It finds each player that the desktop knows (MPRIS: the browsers, the music players). Set it up one time:

```
mkdir -p ~/.local/share/g-os ~/.config/g-os ~/.config/systemd/user
cp sdk/tools/media_agent.py ~/.local/share/g-os/
cp sdk/tools/g-os-media.service ~/.config/systemd/user/
echo 'boards = ["192.168.1.50"]' > ~/.config/g-os/media_agent.toml    # the address of the board (SETUP > WEB PAGE)
systemctl --user enable --now g-os-media
```

The same file takes `name = "DESK"` and `password = "..."` (the web password of the board; then keep the file private:
`chmod 600`). The link is plain HTTP in your own network: the board gets the names of the tracks. Another device can do
the same with the web socket `/ws/media` (the messages: `main/media_hub.h`).

**The face COMPUTER** shows the load of that computer: the processor, each graphics card with its memory, the RAM, the
temperatures and the disks. A value in amber is high (85 % or 88 degrees). The agent reads the load only while a board
shows this face. It needs no more setup; after an update of the agent, copy the file again and restart the service.

### 10.4 PING: your coding agents

PING (from the STORE, for the round boards) lets a coding agent on your computer show you a message or ask you a
question. The agent waits, you choose an answer on the board, and it goes on. It works with the screen off too. A board with a
motor vibrates (SETUP > SOUND > VIBRATION). In DO NOT DISTURB a question still opens and vibrates, with no sound, and a
message goes only into the list. The notice of a question goes by itself after the answer.

1. Open `http://<board address>/apps` on the computer and click **Connect agents** at PING.
2. Click **Show the setup**, look at the board, and tap GIVE.
3. Copy the command for Claude Code or OpenCode (or the JSON for another MCP client) and run it.

The address of the board is in the setup: give the board a fixed address in your router, else the agent loses it. NEW KEY
in PING disconnects all agents. With the
[`ping-questions`](https://github.com/RedLicorice/thinG-OS-apps/tree/main/plugins/ping-questions) add-on you can answer the
questions of OpenCode and Claude Code in the chat or on the board. SETUP > NOTIFICATIONS > PING SERVICE stops it; while it runs, the WiFi stays on.

## 11. The console

The USB serial port of the board has a console (115200 baud). Some useful commands:

```
wifi <name> <password>     connect to a network and save it
wifi list                  the names of the saved networks (never the passwords)
hotspot on | off | auto    the mode of the hotspot
ip                         the address of the board
webpass set <password>     set the web password (webpass off: remove it)
mem                        the free memory
apps                       the installed apps
```
