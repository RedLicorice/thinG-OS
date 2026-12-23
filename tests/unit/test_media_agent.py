#!/usr/bin/env python3
"""The test of the media agent of a computer (sdk/tools/media_agent.py) with no D-Bus and no board: the choice of the
player, the message for the board, when a board gets a new one, the volume of pactl.
Prints "MEDIA AGENT PY OK" at the end. Usage: python tests/unit/test_media_agent.py
"""
import importlib.util
import json
import sys
from pathlib import Path
from unittest import mock

AGENT = Path(__file__).resolve().parents[2] / 'sdk' / 'tools' / 'media_agent.py'


def load():
    """The agent with stand-ins for its two packages (uv installs them for a real run)."""
    names = ('dbus_fast', 'dbus_fast.aio', 'websockets', 'websockets.asyncio', 'websockets.asyncio.client',
             'websockets.exceptions')
    with mock.patch.dict(sys.modules, {n: mock.MagicMock() for n in names}):
        spec = importlib.util.spec_from_file_location('media_agent', AGENT)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
    return mod


def main():
    m = load()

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
    print('MEDIA AGENT PY OK')


if __name__ == '__main__':
    main()
