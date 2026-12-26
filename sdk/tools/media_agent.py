#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.11"
# dependencies = ["dbus-fast>=2.24", "websockets>=13", "psutil>=6", "nvidia-ml-py>=12"]
# ///
"""The media agent of a Linux computer: NOW PLAYING of a board shows what this computer plays, and its keys work here;
the watch face COMPUTER shows the load of this computer (docs/user_guide.md, section 10.3; the messages:
main/media_hub.h).

It reads the players of the desktop (MPRIS over D-Bus: browsers, music players) and the volume of the default output
(pactl), and keeps one web socket open to each board. Nothing is polled: the players and pactl tell their changes, and a
board gets a message only when something changed. A phone that KDE Connect mirrors is not a player of the computer.
The load (processor, GPUs, memory, temperatures, disks) is the one exception: the kernel only counts, and it tells no
change. The agent reads it each 2 seconds, but only while a board shows the face and asks for it.

The settings: ~/.config/g-os/media_agent.toml
    boards = ["192.168.1.50"]   # the addresses of the boards
    name = "DESK"               # the name on the board (default: the name of the computer)
    password = ""               # the web password of the boards, if they have one

Usage: media_agent.py [--config FILE] [--verbose]
"""
import argparse
import asyncio
import base64
import json
import logging
import re
import socket
import time
import tomllib
from pathlib import Path

import psutil
import pynvml
from dbus_fast import Message, MessageType
from dbus_fast.aio import MessageBus
from websockets.asyncio.client import connect
from websockets.exceptions import WebSocketException

LOG = logging.getLogger("media")
MPRIS = "org.mpris.MediaPlayer2."
PLAYER = MPRIS + "Player"
PATH = "/org/mpris/MediaPlayer2"
PROPS = "org.freedesktop.DBus.Properties"
NOT_A_PLAYER = ("kdeconnect", "playerctld")  # (a mirror of the phone; a mirror of the other players)
CMDS = {"play": "Play", "pause": "Pause", "toggle": "PlayPause", "next": "Next", "prev": "Previous"}
SINK = "@DEFAULT_SINK@"
NAME_MAX = 23  # (MEDIA_NAME of main/media_hub.h, with its end)
RETRY_S = 10
LOAD_S = 2  # the time between two loads
GIB = 1 << 30
SYS = Path("/sys")
CPU_SENSORS = ("k10temp", "zenpower", "coretemp", "cpu_thermal")


def first(value):
    """The artists of a track are a list in MPRIS; some players give one text."""
    return ", ".join(map(str, value)) if isinstance(value, (list, tuple)) else str(value or "")


def cut(text, size):
    """At most size bytes of UTF-8, at a whole character."""
    return text.encode()[:size].decode(errors="ignore")


def message(player, props, pos_us, vol):
    """The message of a player for the board (main/media_hub.h); player None = nothing plays."""
    out = {"player": "", "title": "", "artist": "", "album": "", "state": -1, "vol": vol, "pos": -1, "dur": 0}
    if player is None:
        return out
    meta = props.get("Metadata") or {}
    length = meta.get("mpris:length") or 0
    out.update(player=cut(player, 31), title=cut(str(meta.get("xesam:title") or ""), 79),
               artist=cut(first(meta.get("xesam:artist")), 63), album=cut(str(meta.get("xesam:album") or ""), 63),
               state=1 if props.get("PlaybackStatus") == "Playing" else 0,
               pos=round(pos_us / 1e6, 1) if pos_us is not None and length > 0 else -1,
               dur=round(length / 1e6, 1) if length > 0 else 0)
    return out


def choose(players):
    """The bus name of the player to show: one that plays, then one that is paused; the last change goes first."""
    rank = {"Playing": 2, "Paused": 1}
    live = [(rank.get(p["props"].get("PlaybackStatus"), 0), p["at"], n) for n, p in players.items()]
    live = [x for x in live if x[0]]
    return max(live)[2] if live else None


def parse_volume(text):
    """The volume of 'pactl get-sink-volume' in percent, 0..100 (-1 = not known)."""
    m = re.search(r"(\d+)%", text)
    return min(int(m[1]), 100) if m else -1


class Newest:
    """A fast turn of a knob sends many values: while one is on its way to run(), only the newest one waits."""

    def __init__(self, run):
        self.run, self.value = run, None  # (value: None = nothing to do)

    async def put(self, value):
        busy, self.value = self.value is not None, value
        if busy:
            return
        done = None
        try:
            while self.value != done:
                done = self.value
                await self.run(done)
        finally:
            self.value = None


class Desktop:
    """The players and the volume of this computer. changed is set at each change."""

    def __init__(self):
        self.bus = None
        self.players = {}  # bus name -> {"owner", "name", "props", "at"}
        self.vol = -1
        self.volume = Newest(self.set_volume)
        self.place = Newest(self.seek)
        self.changed = asyncio.Event()

    async def call(self, dest, iface, member, sig="", body=(), path=PATH):
        r = await self.bus.call(Message(destination=dest, path=path, interface=iface, member=member, signature=sig,
                                        body=list(body)))
        if r.message_type == MessageType.ERROR:
            raise RuntimeError(f"{member} of {dest}: {r.error_name}")
        return r.body

    async def start(self):
        self.bus = await MessageBus().connect()
        self.bus.add_message_handler(self.on_signal)
        dbus = ("org.freedesktop.DBus", "org.freedesktop.DBus")
        for rule in (f"type='signal',path='{PATH}',interface='{PROPS}',member='PropertiesChanged'",
                     f"type='signal',path='{PATH}',interface='{PLAYER}',member='Seeked'",
                     f"type='signal',interface='{dbus[1]}',member='NameOwnerChanged',arg0namespace='{MPRIS[:-1]}'"):
            await self.call(*dbus, "AddMatch", "s", [rule], "/org/freedesktop/DBus")
        for name in (await self.call(*dbus, "ListNames", path="/org/freedesktop/DBus"))[0]:
            if name.startswith(MPRIS):
                owner = (await self.call(*dbus, "GetNameOwner", "s", [name], "/org/freedesktop/DBus"))[0]
                await self.add(name, owner)

    async def add(self, name, owner):
        app = name[len(MPRIS):]
        if app.startswith(NOT_A_PLAYER):
            return
        try:
            props = (await self.call(name, PROPS, "GetAll", "s", [PLAYER]))[0]
            title = (await self.call(name, PROPS, "Get", "ss", [MPRIS[:-1], "Identity"]))[0].value
        except (RuntimeError, IndexError, AttributeError) as e:
            LOG.info("no player at %s: %s", name, e)
            return
        self.players[name] = {"owner": owner, "name": str(title or app), "at": time.monotonic(),
                              "props": {k: self.plain(v) for k, v in props.items()}}
        LOG.info("a player: %s (%s)", title, name)
        self.changed.set()

    @staticmethod
    def plain(v):
        v = getattr(v, "value", v)
        return {k: getattr(x, "value", x) for k, x in v.items()} if isinstance(v, dict) else v

    def on_signal(self, m):
        if m.message_type != MessageType.SIGNAL:
            return
        if m.member == "NameOwnerChanged":
            name, _, new = m.body
            if name.startswith(MPRIS):
                if self.players.pop(name, None):
                    self.changed.set()
                if new:
                    asyncio.create_task(self.add(name, new))
            return
        if m.path != PATH:
            return
        for p in self.players.values():
            if p["owner"] == m.sender:
                if m.member == "PropertiesChanged" and m.body[0] == PLAYER:
                    p["props"].update({k: self.plain(v) for k, v in m.body[1].items()})
                    p["at"] = time.monotonic()
                self.changed.set()

    async def state(self):
        # (a value on its way goes over the old one: the board must not jump back in the middle of a turn)
        vol = self.volume.value if self.volume.value is not None else self.vol
        name = choose(self.players)
        if name is None:
            return message(None, {}, None, vol)
        p = self.players[name]
        try:
            pos = (await self.call(name, PROPS, "Get", "ss", [PLAYER, "Position"]))[0].value
        except (RuntimeError, IndexError, AttributeError):
            pos = None
        if self.place.value is not None:
            pos = self.place.value * 1e6
        return message(p["name"], p["props"], pos, vol)

    async def command(self, cmd, to=None):
        if cmd in ("vol_up", "vol_down"):
            now = self.volume.value if self.volume.value is not None else self.vol if self.vol >= 0 else 50
            await self.volume.put(max(0, min(100, now + (5 if cmd == "vol_up" else -5))))
            return
        if cmd == "seek":
            await self.place.put(float(to))
            return
        name = choose(self.players)
        if cmd in CMDS and name:
            await self.call(name, PLAYER, CMDS[cmd])

    async def set_volume(self, vol):
        await self.pactl("set-sink-volume", SINK, f"{vol}%")
        self.vol = vol

    async def seek(self, to):
        name = choose(self.players)
        if not name:
            return
        track = (self.players[name]["props"].get("Metadata") or {}).get("mpris:trackid")
        if track:
            await self.call(name, PLAYER, "SetPosition", "ox", [track, int(to * 1e6)])
        else:  # (a player with no track id knows only a way from the place now)
            pos = (await self.call(name, PROPS, "Get", "ss", [PLAYER, "Position"]))[0].value
            await self.call(name, PLAYER, "Seek", "x", [int(to * 1e6) - pos])

    @staticmethod
    async def pactl(*args):
        p = await asyncio.create_subprocess_exec("pactl", *args, stdout=asyncio.subprocess.PIPE,
                                                 stderr=asyncio.subprocess.DEVNULL)
        return (await p.communicate())[0].decode(errors="replace")

    async def read_volume(self):
        vol = parse_volume(await self.pactl("get-sink-volume", SINK))
        if vol != self.vol:
            self.vol = vol
            self.changed.set()

    async def watch_volume(self):
        """pactl subscribe tells each change of an output (it ends when the sound server starts again)."""
        while True:
            await self.read_volume()
            p = await asyncio.create_subprocess_exec("pactl", "subscribe", stdout=asyncio.subprocess.PIPE,
                                                     stderr=asyncio.subprocess.DEVNULL)
            try:
                async for line in p.stdout:
                    if b"on sink #" in line or b"on server" in line:
                        await self.read_volume()
            finally:
                if p.returncode is None:
                    p.kill()
            await asyncio.sleep(RETRY_S)


def number(path):
    """The whole number in a file of /sys, or None."""
    try:
        return int(path.read_text())
    except (OSError, ValueError):
        return None


def used(part, whole):
    """The memory in use, for the board: "19/31 GB"."""
    return f"{part / GIB:.1f}/{whole / GIB:.0f} GB" if whole < 10 * GIB else f"{part / GIB:.0f}/{whole / GIB:.0f} GB"


def gauge(name, pct, temp=-1, part=0, whole=0, vram=False):
    return {"n": cut(name, 13), "v": round(pct), "m": round(100 * part / whole) if vram and whole else -1,
            "t": -1 if temp is None else round(temp), "s": used(part, whole) if whole else ""}


def places(cpu, ram, gpus):
    """The four places of the face: the processor and a GPU at the top, the memory and a second GPU under them."""
    return [cpu, gpus[0] if gpus else {}, ram, gpus[1] if len(gpus) > 1 else {}]


class Load:
    """The load of this computer. The boards share one reading."""

    def __init__(self):
        self.at, self.last, self.lock = 0.0, None, asyncio.Lock()
        try:
            pynvml.nvmlInit()
            self.nvidia = [pynvml.nvmlDeviceGetHandleByIndex(i) for i in range(pynvml.nvmlDeviceGetCount())]
        except pynvml.NVMLError as e:
            LOG.info("no NVIDIA GPU: %s", e)
            self.nvidia = []

    async def message(self):
        async with self.lock:
            now = time.monotonic()
            if self.last is None or now - self.at > LOAD_S / 2:
                # (after a pause the counters of the processor are old: measure a short time)
                self.last = await asyncio.to_thread(self.read, None if now - self.at < 5 * LOAD_S else 0.3)
                self.at = time.monotonic()
            return self.last

    def read(self, interval):
        cpu, mem = psutil.cpu_percent(interval), psutil.virtual_memory()
        temps = psutil.sensors_temperatures()
        temp = next((temps[s][0].current for s in CPU_SENSORS if temps.get(s)), None)
        gpus = [g for g in map(self.read_nvidia, self.nvidia) if g] + self.read_amd()
        ram = gauge("RAM", mem.percent, None, mem.total - mem.available, mem.total)
        return {"load": places(gauge("CPU", cpu, temp), ram, gpus), "disks": self.read_disks()}

    @staticmethod
    def asleep(device):
        """A GPU that the system switched off: a question to its driver would switch it on again."""
        try:
            return (device / "power/runtime_status").read_text().strip() == "suspended"
        except OSError:
            return False

    def read_nvidia(self, h):
        try:
            name = re.sub(r"^NVIDIA |GeForce | Laptop GPU$", "", pynvml.nvmlDeviceGetName(h))
            bus = pynvml.nvmlDeviceGetPciInfo(h).busId.lower()[-12:]  # (NVML writes the domain with 8 digits, /sys with 4)
            if self.asleep(SYS / "bus/pci/devices" / bus):
                return gauge(name, 0) | {"s": "ASLEEP"}
            mem = pynvml.nvmlDeviceGetMemoryInfo(h)
            return gauge(name, pynvml.nvmlDeviceGetUtilizationRates(h).gpu,
                         pynvml.nvmlDeviceGetTemperature(h, pynvml.NVML_TEMPERATURE_GPU), mem.used, mem.total, True)
        except pynvml.NVMLError as e:
            LOG.debug("NVIDIA: %s", e)
            return None

    def read_amd(self):
        out = []
        for dev in sorted(SYS.glob("class/drm/card[0-9]/device")):
            if not (dev / "gpu_busy_percent").exists():
                continue
            if self.asleep(dev):
                out.append(gauge("RADEON", 0) | {"s": "ASLEEP"})
                continue
            milli = next((number(f) for f in dev.glob("hwmon/hwmon*/temp1_input")), None)
            part, whole = (number(dev / f"mem_info_vram_{k}") or 0 for k in ("used", "total"))
            if whole < GIB:  # (a GPU in the processor: this is a small fixed part, and it works in the RAM)
                part, whole = (v + (number(dev / f"mem_info_gtt_{k}") or 0)
                               for v, k in ((part, "used"), (whole, "total")))
            out.append(gauge("RADEON", number(dev / "gpu_busy_percent") or 0, milli and milli / 1000, part, whole, True))
        return out

    @staticmethod
    def read_disks():
        out, seen = [], set()
        for p in psutil.disk_partitions():  # (only real devices)
            if p.device in seen or p.fstype in ("squashfs", "iso9660") or p.mountpoint.startswith("/boot"):
                continue
            seen.add(p.device)
            try:
                pct = psutil.disk_usage(p.mountpoint).percent
            except OSError:
                continue
            # (/sys/class/block/<partition> is inside the folder of its disk; the sensor belongs to the device over it)
            block = (SYS / "class/block" / Path(p.device).resolve().name).resolve()
            milli = next((number(f) for d in (block, block.parent) for w in ("device/hwmon*", "device/hwmon/hwmon*")
                          for f in d.glob(w + "/temp1_input")), None)
            name = "/" if p.mountpoint == "/" else Path(p.mountpoint).name
            out.append({"n": cut(name, 13), "v": round(pct), "t": round(milli / 1000) if milli else -1})
        return out[:6]  # (PC_DISKS of main/media_hub.h)


def moved(old, new, seconds):
    """True when the board must know new: a changed field, or a place in the track that is not where the time put it."""
    if old is None or any(old[k] != new[k] for k in new if k != "pos"):
        return True
    return abs(new["pos"] - (old["pos"] + (seconds if old["state"] == 1 and old["pos"] >= 0 else 0))) > 2


class Board:
    """The link to one board: it connects again by itself."""

    def __init__(self, addr, name, password, desktop, load):
        self.addr, self.name, self.desktop, self.load = addr, name, desktop, load
        self.load_until, self.load_task = 0.0, None
        auth = base64.b64encode(f":{password}".encode()).decode()
        self.headers = {"Authorization": f"Basic {auth}"} if password else {}
        self.wake = asyncio.Event()
        self.jobs = set()  # (asyncio keeps no strong reference to a task)

    async def send(self, ws):
        await ws.send(json.dumps({"hello": self.name}))
        last, at = None, 0.0
        while True:
            self.wake.clear()
            now, new = time.monotonic(), await self.desktop.state()
            if moved(last, new, now - at):
                await ws.send(json.dumps(new, ensure_ascii=False))
                LOG.debug("%s <- %s", self.addr, new)
                last, at = new, now
            await self.wake.wait()
            await asyncio.sleep(0.15)  # (a new track is some signals in a row: one message)

    def show_load(self, ws, seconds):
        """The board shows the load: send it for some seconds more (the board asks again while it shows it)."""
        self.load_until = time.monotonic() + min(float(seconds), 60)
        if self.load_task is None or self.load_task.done():
            self.load_task = asyncio.create_task(self.send_load(ws))

    async def send_load(self, ws):
        try:
            while time.monotonic() < self.load_until:
                msg = await self.load.message()
                await ws.send(json.dumps(msg, ensure_ascii=False))
                LOG.debug("%s <- %s", self.addr, msg)
                await asyncio.sleep(LOAD_S)
        except (OSError, WebSocketException) as e:
            LOG.debug("%s: %s", self.addr, e)

    async def obey(self, cmd, to):
        try:
            await self.desktop.command(cmd, to)
        except (ValueError, TypeError, IndexError, AttributeError, RuntimeError) as e:
            LOG.warning("%s: %s: %s", self.addr, cmd, e)

    async def receive(self, ws):
        async for text in ws:
            try:
                msg = json.loads(text)
                LOG.debug("%s -> %s", self.addr, msg)
                if msg.get("cmd") == "load":
                    self.show_load(ws, msg.get("to") or 0)
                    continue
                # (a task: a player that answers late must not hold the next click)
                t = asyncio.create_task(self.obey(msg.get("cmd"), msg.get("to")))
                self.jobs.add(t)
                t.add_done_callback(self.jobs.discard)
            except (ValueError, TypeError, AttributeError) as e:
                LOG.warning("%s: %s", self.addr, e)

    async def run(self):
        while True:
            try:
                # (a board in power save answers late: a rare ping, with much time for its answer)
                async with connect(f"ws://{self.addr}/ws/media", additional_headers=self.headers, compression=None,
                                   open_timeout=8, ping_interval=60, ping_timeout=30, proxy=None) as ws:
                    LOG.info("%s: connected", self.addr)
                    tasks = [asyncio.create_task(self.send(ws)), asyncio.create_task(self.receive(ws))]
                    done, rest = await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
                    for t in (*rest, *([self.load_task] if self.load_task else [])):
                        t.cancel()
                    await asyncio.gather(*rest, return_exceptions=True)
                    for t in done:
                        t.result()
                LOG.info("%s: the board closed the link", self.addr)
            except (OSError, WebSocketException) as e:  # (OSError: also the timeout)
                LOG.debug("%s: %s", self.addr, e or type(e).__name__)
            await asyncio.sleep(RETRY_S)


async def main(cfg):
    desktop = Desktop()
    await desktop.start()
    name = cut(str(cfg.get("name") or socket.gethostname()), NAME_MAX)
    load = Load()
    boards = [Board(a, name, cfg.get("password", ""), desktop, load) for a in cfg["boards"]]

    async def spread():
        while True:
            await desktop.changed.wait()
            desktop.changed.clear()
            for b in boards:
                b.wake.set()

    async with asyncio.TaskGroup() as g:
        g.create_task(desktop.watch_volume())
        g.create_task(spread())
        g.create_task(desktop.bus.wait_for_disconnect())
        for b in boards:
            g.create_task(b.run())


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--config", type=Path, default=Path.home() / ".config/g-os/media_agent.toml")
    ap.add_argument("--verbose", action="store_true")
    a = ap.parse_args()
    logging.basicConfig(level=logging.INFO, format="%(message)s")
    LOG.setLevel(logging.DEBUG if a.verbose else logging.INFO)
    conf = tomllib.loads(a.config.read_text()) if a.config.exists() else {}
    if not conf.get("boards"):
        raise SystemExit(f'no boards in {a.config}: write boards = ["the address of the board"]')
    try:
        asyncio.run(main(conf))
    except KeyboardInterrupt:
        pass
