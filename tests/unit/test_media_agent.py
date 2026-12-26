#!/usr/bin/env python3
"""The test of the media agent of a computer (sdk/tools/media_agent.py) with no D-Bus and no board: the choice of the
player, the message for the board, when a board gets a new one, the volume of pactl, the load of the computer.
Prints "MEDIA AGENT PY OK" at the end. Usage: python tests/unit/test_media_agent.py
"""
import asyncio
import importlib.util
import json
import sys
from pathlib import Path
from unittest import mock

AGENT = Path(__file__).resolve().parents[2] / 'sdk' / 'tools' / 'media_agent.py'


def load():
    """The agent with stand-ins for its packages (uv installs them for a real run)."""
    names = ('dbus_fast', 'dbus_fast.aio', 'websockets', 'websockets.asyncio', 'websockets.asyncio.client',
             'websockets.exceptions', 'psutil', 'pynvml')
    with mock.patch.dict(sys.modules, {n: mock.MagicMock() for n in names}):
        spec = importlib.util.spec_from_file_location('media_agent', AGENT)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
    return mod


async def turns(m):
    """A fast turn of the knob: each click counts, and only the newest value goes to the computer."""
    d, calls = m.Desktop(), []

    async def pactl(*args):
        await asyncio.sleep(0)
        calls.append(args[-1])

    async def call(name, iface, member, sig='', body=()):
        await asyncio.sleep(0)
        calls.append((member, *body))
        return [mock.Mock(value=20_000_000)]
    d.pactl, d.call, d.vol = pactl, call, 40
    await asyncio.gather(*(d.command('vol_up') for _ in range(4)), d.command('vol_down'))
    assert calls[-1] == '55%' and len(calls) == 2 and d.vol == 55 and d.volume.value is None

    d.players['x'] = {'name': 'X', 'at': 1, 'props': {'PlaybackStatus': 'Playing', 'Metadata': {'mpris:trackid': '/t'}}}
    calls.clear()
    await asyncio.gather(*(d.command('seek', s) for s in (30, 35, 40)))
    assert calls == [('SetPosition', '/t', 30_000_000), ('SetPosition', '/t', 40_000_000)] and d.place.value is None
    d.players['x']['props']['Metadata'] = {}
    calls.clear()
    await d.command('seek', 25.5)
    assert calls[-1] == ('Seek', 5_500_000)


async def load_lease(m):
    """A board gets the load only as long as it asked for it, and one task sends it."""
    sent = []

    class Socket:
        async def send(self, text):
            sent.append(json.loads(text))

    class Load:
        async def message(self):
            return {'load': [], 'disks': []}
    m.WebSocketException = ConnectionError
    m.LOAD_S = 0.01
    b, ws = m.Board('x', 'PC', '', None, Load()), Socket()
    b.show_load(ws, 0.05)
    first = b.load_task
    b.show_load(ws, 0.05)
    assert b.load_task is first
    await asyncio.wait_for(first, 2)
    count = len(sent)
    assert 2 <= count <= 10
    await asyncio.sleep(0.03)
    assert len(sent) == count
    b.show_load(ws, 0.02)
    await asyncio.wait_for(b.load_task, 2)
    assert len(sent) > count


def main():
    m = load()
    asyncio.run(load_lease(m))
    gib = 1 << 30
    assert m.used(19.4 * gib, 31 * gib) == '19/31 GB' and m.used(2.44 * gib, 8 * gib) == '2.4/8 GB'
    assert m.gauge('RTX 4070', 81.6, 64, 2 * gib, 8 * gib, True) == {'n': 'RTX 4070', 'v': 82, 'm': 25, 't': 64,
                                                                    's': '2.0/8 GB'}
    ram = m.gauge('RAM', 61, None, 19 * gib, 31 * gib)
    assert ram['m'] == ram['t'] == -1
    cpu, gpu = m.gauge('CPU', 5, 50), m.gauge('G' * 40, 100, 100, 99 * gib, 100 * gib, True)
    assert m.places(cpu, ram, []) == [cpu, {}, ram, {}] and m.places(cpu, ram, [gpu] * 3) == [cpu, gpu, ram, gpu]
    # (MSG_MAX of main/web_media.c)
    disks = [{'n': 'd' * 13, 'v': 100, 't': 100}] * 6
    assert len(json.dumps({'load': m.places(cpu, ram, [gpu] * 2), 'disks': disks})) < 1024

    def player(status, at):
        return {'props': {'PlaybackStatus': status}, 'at': at}

    assert m.choose({}) is None
    assert m.choose({'a': player('Stopped', 9)}) is None
    assert m.choose({'a': player('Paused', 9), 'b': player('Playing', 1), 'c': player('Stopped', 10)}) == 'b'
    assert m.choose({'a': player('Paused', 1), 'b': player('Paused', 2)}) == 'b'

    props = {'PlaybackStatus': 'Playing', 'Metadata': {
        'xesam:title': 'è' * 60, 'xesam:artist': ['A', 'B'], 'mpris:length': 60_000_000}}
    msg = m.message('Player', props, 10_500_000, 40)
    assert msg['title'] == 'è' * 39 and msg['artist'] == 'A, B' and msg['album'] == ''  # (79 bytes: a whole character)
    assert (msg['state'], msg['vol'], msg['pos'], msg['dur']) == (1, 40, 10.5, 60)
    live = m.message('Player', {'PlaybackStatus': 'Paused', 'Metadata': {}}, 5_000_000, 40)  # (a live stream)
    assert (live['state'], live['pos'], live['dur']) == (0, -1, 0)
    nothing = m.message(None, {}, None, -1)
    assert set(nothing) == set(msg) and nothing['state'] == -1
    # (MSG_MAX of main/web_media.c)
    assert len(json.dumps(m.message('p' * 99, {'Metadata': {'xesam:title': '"' * 99, 'xesam:artist': '"' * 99,
                                                            'xesam:album': '"' * 99}}, 0, 0))) < 1024

    assert m.moved(None, msg, 0) and not m.moved(msg, dict(msg), 0)
    assert not m.moved(msg, dict(msg, pos=20.5), 10) and m.moved(msg, dict(msg, pos=50.0), 10)
    paused = dict(msg, state=0)
    assert m.moved(msg, paused, 0) and not m.moved(paused, dict(paused), 500)

    assert m.parse_volume('Volume: front-left: 26214 /  40% / -23,88 dB') == 40
    assert m.parse_volume('Volume: 98304 / 150% / 10 dB') == 100 and m.parse_volume('') == -1
    asyncio.run(turns(m))
    print('MEDIA AGENT PY OK')


if __name__ == '__main__':
    main()
