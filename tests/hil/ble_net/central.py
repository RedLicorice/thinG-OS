# BLE NET end-to-end test on Linux: a bleak central that bonds with the board, subscribes to tx and runs the Go relay
# core (relayhelper.bin) as the phone side. Usage: central.py <board address> <seconds> [helper]
# The helper: `go build -o relayhelper.bin` in relayhelper/ (needs the thinG-companion checkout next to tfn-os). The
# board must run a test firmware with CONFIG_TFN_BLE_NET_TEST_ANY_BOND=y (a bonded PC stands in for the iPhone).
# interop.c: the firmware wire codec against the same helper over pipes, no radio.
import asyncio
import struct
import subprocess
import sys

from bleak import BleakClient

RX = "e8b80002-4f68-4ef0-85dd-4ab07ad0037c"
TX = "e8b80003-4f68-4ef0-85dd-4ab07ad0037c"
HELPER = sys.argv[3] if len(sys.argv) > 3 else "relayhelper.bin"


async def main(addr, secs):
    async with BleakClient(addr, timeout=30) as c:
        print("connected, mtu", c.mtu_size, flush=True)
        try:
            await c.pair()
            print("paired", flush=True)
        except Exception as e:
            print("pair:", e, flush=True)
        svc = c.services.get_service("e8b80001-4f68-4ef0-85dd-4ab07ad0037c")
        print("service", svc, flush=True)
        p = await asyncio.create_subprocess_exec(HELPER, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        n_in = n_out = 0

        def on_note(_, data: bytearray):
            nonlocal n_in
            n_in += len(data)
            p.stdin.write(struct.pack("<H", len(data)) + bytes(data))

        await c.start_notify(TX, on_note)
        print("subscribed", flush=True)

        async def writer():
            nonlocal n_out
            while True:
                h = await p.stdout.readexactly(2)
                b = await p.stdout.readexactly(struct.unpack("<H", h)[0])
                await c.write_gatt_char(RX, b, response=False)
                n_out += len(b)

        w = asyncio.create_task(writer())
        await asyncio.sleep(secs)
        print("bytes from the board %d, to the board %d" % (n_in, n_out), flush=True)
        w.cancel()
        await c.stop_notify(TX)
        p.stdin.close()
        await p.wait()


asyncio.run(main(sys.argv[1], float(sys.argv[2])))
