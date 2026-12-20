# The phone of GATT ECHO (app_gattecho.c): a computer with Bluetooth LE finds the board by the UUID of the service of
# the app, connects with no pairing, and checks the echo (write with and without response), the MTU, and the speed of a
# stream of notifications (as fast as the radio takes it, and at the rate of the voice of MINERVA: 32000 bytes a second).
#
#   uv run --with bleak python sdk/examples/gattecho/gatt_test.py [--seconds 5] [--rate 32000] [--hold 70]
#                                                                 [--address <mac>]
# --hold: keep the link this long after the tests, then ask again (the board must not drop or pair a central)
import argparse
import asyncio
import struct
import sys
import time

from bleak import BleakClient, BleakScanner

SVC = '74666e2d-6761-7474-0000-6563686f0010'
RX = '74666e2d-6761-7474-0000-6563686f0011'
TX = '74666e2d-6761-7474-0000-6563686f0012'


class Link:
    def __init__(self):
        self.q = asyncio.Queue()
        self.seq = []
        self.bytes = 0
        self.streaming = False
        self.t = []

    def on_tx(self, _char, data):
        if self.streaming and not data.startswith(b'!end'):
            self.bytes += len(data)
            self.seq.append(struct.unpack_from('<I', data)[0])
            self.t.append(time.monotonic())
        else:
            self.q.put_nowait(bytes(data))

    async def answer(self, timeout=5.0):
        return await asyncio.wait_for(self.q.get(), timeout)


async def stream(c, link, cmd, seconds):
    link.seq, link.t, link.bytes, link.streaming = [], [], 0, True
    t0 = time.monotonic()
    await c.write_gatt_char(RX, cmd.encode(), response=True)
    end = await link.answer(seconds + 10)
    link.streaming = False
    # (the rate of the packets: from the first to the last one, without the time of the command)
    dt = link.t[-1] - link.t[0] if len(link.t) > 1 else time.monotonic() - t0
    lost = sum(b - a - 1 for a, b in zip(link.seq, link.seq[1:]) if b > a + 1)
    order = sum(1 for a, b in zip(link.seq, link.seq[1:]) if b <= a)
    print('%s: %d packets, %d bytes in %.2f s = %.1f KB/s, lost %d, out of order %d; board: %s'
          % (cmd, len(link.seq), link.bytes, dt, link.bytes / dt / 1000, lost, order, end.decode()))
    return link.bytes / dt, lost


async def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--address', default='')
    ap.add_argument('--seconds', type=float, default=5)
    ap.add_argument('--rate', type=int, default=32000)
    ap.add_argument('--hold', type=float, default=0)
    a = ap.parse_args()
    if a.address:
        dev = a.address
    else:
        print('scanning for the service %s ...' % SVC)
        dev = await BleakScanner.find_device_by_filter(
            lambda d, adv: SVC in [u.lower() for u in adv.service_uuids], timeout=20)
        if not dev:
            sys.exit('no board advertises the service')
        print('found %s %s' % (dev.address, dev.name))
    link = Link()
    t0 = time.monotonic()
    async with BleakClient(dev, timeout=30) as c:
        print('connected in %.1f s, MTU %d, paired: no pairing asked' % (time.monotonic() - t0, c.mtu_size))
        await c.start_notify(TX, link.on_tx)
        await asyncio.sleep(0.5)
        ok = True
        for resp in (True, False):
            msg = b'hello %s' % (b'with' if resp else b'without')
            await c.write_gatt_char(RX, msg, response=resp)
            got = await link.answer()
            print('echo (%s response): %s' % ('with' if resp else 'without', 'OK' if got == msg else 'BAD %r' % got))
            ok &= got == msg
        big = bytes(range(200))
        await c.write_gatt_char(RX, big, response=False)
        got = await link.answer()
        print('echo of 200 bytes: %s' % ('OK' if got == big else 'BAD (%d bytes)' % len(got)))
        ok &= got == big
        await c.write_gatt_char(RX, b'!i', response=True)
        print('board: %s' % (await link.answer()).decode())
        ms = int(a.seconds * 1000)
        fast, _ = await stream(c, link, '!s%d' % ms, a.seconds)
        paced, lost = await stream(c, link, '!r%d,%d' % (ms, a.rate), a.seconds)
        # (97 %: the time of the first and the last packet on the PC, not on the board)
        ok &= fast >= a.rate * 0.97 and lost == 0 and paced >= a.rate * 0.97
        if a.hold:
            t1 = time.monotonic()
            while time.monotonic() - t1 < a.hold and c.is_connected:
                await asyncio.sleep(1)
            # (the board can be in its screen saver now: the app does not run, but the link answers the write)
            await c.write_gatt_char(RX, b'x', response=True)
            print('after %.0f s of link: connected %s, a write answered' % (time.monotonic() - t1, c.is_connected))
            ok &= c.is_connected
        await c.stop_notify(TX)
    print('RESULT: %s' % ('PASS' if ok else 'FAIL'))
    sys.exit(0 if ok else 1)


asyncio.run(main())
