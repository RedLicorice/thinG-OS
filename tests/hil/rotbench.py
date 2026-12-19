#!/usr/bin/env python3
"""The bench and the check of the free turn of the AMOLED-1.75C (CONFIG_TFN_FREE_ROTATE, main/rotate.h).

  uv run --with pyserial --with pillow --with numpy python tests/hil/rotbench.py --port PORT [--lock FILE]
      [--angles 0,30,45,90,137] [--secs 22] [--check-angle 30] [--quick] [--out FILE.json] [--pics DIR]

For each angle ("rot <a>": a fixed theta) and each scene, the tool reads the log of the board for --secs seconds:
the flush time and the frames of "board: lcd: ..." (only the lines whose 10 s lie in the scene) and the fps of
"main: <APP>: F fps" (a line of each 300 frames: only when they lie in the scene, so a slow scene has none).
The scenes: MENU and SETUP (the round frame 466), and SETUP in the CoreS3 frame + border and in the round frame
412 ("rot frame 0|1": the slim firmware of the 1.75C has no app of these frames).

THE CHECK, at --check-angle: "shot" (the frame of the app), "pshot" (what the panel shows), "shot" again. The tool
turns the first shot with the reference mapping of board_am175.c (rot_chunk_*: the pixel centre turned by -phi about
(233, 233), nearest neighbour) and compares it with pshot inside the circle (the CoreS3 frame: only the picture and
its dark line; the ambient border is not compared). It gives the mean error (0..255 for each channel) and the part of
the pixels with an error over 24 in a channel. The pixels that change between the two shots (an animation) are not in
the score ("moved %"; mae_all and bad_all_pct in the JSON include them).

--quick: the angles 0 and 30, the scenes MENU and SETUP. --lock: an flock file that the tool holds while the port is
open (other tools of the same board wait). Opening the port restarts the board: the tool waits --boot seconds.
At the end the board gets "rot auto", the menu and "quiet 0".
"""
import argparse
import base64
import contextlib
import fcntl
import json
import math
import re
import sys
import threading
import time

PANEL = 466
NAT = 412
LCD_W, LCD_H = 240, 320
PIC_X0, PIC_Y0, PIC_W, PIC_H = 94, 47, 280, 372
LINE_W = 2
ORIENT_NATIVE = 0x100
ORIENT_RHI = 0x800

# the scenes: name, the commands, the flush path
SCENES = {
    'MENU': (['open menu'], 'rhi'),
    'SETUP': (['open SETUP'], 'rhi'),
    'FRAME': (['open SETUP', 'sleep 2', 'rot frame 0'], 'frame'),
    'NAT412': (['open SETUP', 'sleep 2', 'rot frame 1'], 'native'),
}

LCD_RX = re.compile(r'board: lcd: (\d+) frames in (\d+) s \((.*?)\), a flush ([\d.]+) ms '
                    r'\(([\d.]+) ms of it waits for the SPI; the band ([\d.]+)')
FPS_RX = re.compile(r'main: (.+): ([\d.]+) fps')
ROT_RX = re.compile(r'ROT mode (\S+) forced (\d) theta (\S+) phi (\S+) orient (\d+) shown 0x([0-9A-F]+) sphi (\S+)')


def say(*a):
    print(*a, flush=True)


class Console:
    """The serial port with a reader thread: each line with the time it came."""

    def __init__(self, port):
        import serial
        self.s = serial.Serial()
        self.s.port = port
        self.s.baudrate = 115200
        self.s.dtr = False
        self.s.rts = False
        self.s.timeout = 0.05
        self.s.open()
        self.lines = []
        self.lock = threading.Lock()
        self.run = True
        self.t = threading.Thread(target=self._read, daemon=True)
        self.t.start()

    def _read(self):
        buf = b''
        while self.run:
            try:
                buf += self.s.read(65536)
            except Exception:
                break
            while b'\n' in buf:
                ln, buf = buf.split(b'\n', 1)
                with self.lock:
                    self.lines.append((time.time(), ln.decode('utf-8', 'replace').rstrip('\r')))

    def mark(self):
        with self.lock:
            return len(self.lines)

    def since(self, m):
        with self.lock:
            return list(self.lines[m:])

    def cmd(self, c):
        self.s.write((c + '\n').encode())

    def wait(self, rx, m, timeout):
        """The first line after mark m that matches rx (or None at the timeout)."""
        rx = re.compile(rx)
        end = time.time() + timeout
        while time.time() < end:
            for _, ln in self.since(m):
                if rx.search(ln):
                    return ln
            time.sleep(0.05)
        return None

    def close(self):
        self.run = False
        time.sleep(0.1)
        self.s.close()


def run_cmds(con, cmds):
    for c in cmds:
        if c.startswith('sleep '):
            time.sleep(float(c[6:]))
        else:
            con.cmd(c)
            time.sleep(0.3)


def rot_state(con):
    m = con.mark()
    con.cmd('rot')
    ln = con.wait(ROT_RX.pattern, m, 5)
    if not ln:
        return None
    g = ROT_RX.search(ln)
    return {'mode': g[1], 'forced': int(g[2]), 'theta': float(g[3]), 'phi': float(g[4]), 'orient': int(g[5]),
            'shown': int(g[6], 16), 'sphi': float(g[7])}


def grab_once(con, kind):
    """'shot' or 'pshot': (w, h, numpy uint16 array h x w) or None (a line of another task in the picture lines)."""
    import numpy as np
    head, mark = ('SHOT', '#S') if kind == 'shot' else ('PSHOT', '#P')
    m = con.mark()
    con.cmd(kind)
    if not con.wait(r'^%s (END|FAILED)' % head, m, 60):
        return None
    lines = [ln for _, ln in con.since(m)]
    hd = [ln for ln in lines if re.match(r'^%s \d+ \d+$' % head, ln)]
    if not hd:
        return None
    w, h = map(int, hd[0].split()[1:3])
    body = [ln[2:] for ln in lines if ln.startswith(mark)]
    if any(len(x) != 1024 for x in body[:-1]) or sum(len(x) for x in body) != (w * h * 2 + 2) // 3 * 4:
        bad = [x for x in body[:-1] if len(x) != 1024]
        say('%s: %d picture lines, %d of a bad length%s' % (kind, len(body), len(bad),
                                                           (': ' + repr(bad[0][:60])) if bad else ''))
        return None
    data = base64.b64decode(''.join(body))
    return w, h, np.frombuffer(data, dtype='>u2').astype(np.uint16).reshape(h, w)


def grab(con, kind, tries=3):
    for _ in range(tries):
        r = grab_once(con, kind)
        if r:
            return r
        say('%s: a bad picture, again' % kind)
    return None


def logical_index(o, px, py, w, h):
    """The index in the logical frame of the physical point (px, py) of a w x h physical frame (tables_orient)."""
    if o == 0:
        return py * w + px
    if o == 1:
        return (h - 1 - py) * w + (w - 1 - px)
    if o == 2:
        return (w - 1 - px) * h + py
    return px * h + (h - 1 - py)


def reference(shot, shown, phi):
    """The panel picture of the reference mapping, and the mask of the pixels to compare."""
    import numpy as np
    f = np.float32
    fb = shot.reshape(-1)
    o = shown & 0xFF
    rad = f(phi) * f(math.pi) / f(180)
    c, s = f(math.cos(float(rad))), f(math.sin(float(rad)))
    y, x = np.mgrid[0:PANEL, 0:PANEL]
    dx = x.astype(f) + f(0.5) - f(PANEL / 2)
    dy = y.astype(f) + f(0.5) - f(PANEL / 2)
    qx = f(PANEL / 2) + c * dx + s * dy
    qy = f(PANEL / 2) - s * dx + c * dy
    circle = (dx * dx + dy * dy) <= f(231 * 231)
    if shown & ORIENT_RHI:
        px = np.clip(np.floor(qx).astype(int), 0, PANEL - 1)
        py = np.clip(np.floor(qy).astype(int), 0, PANEL - 1)
        return fb[logical_index(o, px, py, PANEL, PANEL)], circle
    if shown & ORIENT_NATIVE:
        px = np.clip(np.floor(qx * f(NAT) / f(PANEL)).astype(int), 0, NAT - 1)
        py = np.clip(np.floor(qy * f(NAT) / f(PANEL)).astype(int), 0, NAT - 1)
        return fb[logical_index(o, px, py, NAT, NAT)], circle
    u, v = qx - f(PIC_X0), qy - f(PIC_Y0)
    pic = (u >= 0) & (u < PIC_W) & (v >= 0) & (v < PIC_H)
    line = (u >= -LINE_W) & (u < PIC_W + LINE_W) & (v >= -LINE_W) & (v < PIC_H + LINE_W) & ~pic
    px = np.clip((u * f(LCD_W) / f(PIC_W)).astype(int), 0, LCD_W - 1)
    py = np.clip((v * f(LCD_H) / f(PIC_H)).astype(int), 0, LCD_H - 1)
    ref = np.where(pic, fb[logical_index(o, px, py, LCD_W, LCD_H)], 0).astype(np.uint16)
    return ref, circle & (pic | line)


def rgb(a):
    import numpy as np
    a = a.astype(np.int32)
    return np.stack([((a >> 11) & 31) << 3, ((a >> 5) & 63) << 2, (a & 31) << 3], axis=-1)


def compare(ref, pshot, mask):
    import numpy as np
    d = np.abs(rgb(ref) - rgb(pshot))[mask]
    if not d.size:
        return 0.0, 0.0
    return float(d.mean()), float((d.max(axis=1) > 24).mean() * 100)


def save_png(path, a):
    from PIL import Image
    Image.fromarray(rgb(a).astype('uint8'), 'RGB').save(path)


def measure(con, angle, scene, secs):
    cmds, path = SCENES[scene]
    con.cmd('wake')
    run_cmds(con, cmds)
    st = rot_state(con)
    t0 = time.time()
    m = con.mark()
    while time.time() - t0 < secs:
        time.sleep(min(6, secs - (time.time() - t0)))
        con.cmd('wake')  # (no screen saver while the tool measures)
    lcd, fps = [], []
    for t, ln in con.since(m):
        if t - t0 < 10.3:
            continue  # (the 10 s of this line began before the scene)
        g = LCD_RX.search(ln)
        if g:
            n, sec = int(g[1]), int(g[2])
            lcd.append({'frames10': n * 10.0 / max(sec, 1), 'flush_ms': float(g[4]), 'spi_ms': float(g[5]),
                        'band_ms': float(g[6]), 'path': g[3]})
        g = FPS_RX.search(ln)
        if g and t - t0 >= 300 / max(float(g[2]), 0.1):
            fps.append(float(g[2]))  # (the line of each 300 frames: only when all 300 lie in the scene)
    mean = (lambda k: round(sum(x[k] for x in lcd) / len(lcd), 2) if lcd else None)
    return {'angle': angle, 'scene': scene, 'path': path, 'phi': st['phi'] if st else None,
            'shown': hex(st['shown']) if st else None, 'flush_ms': mean('flush_ms'), 'turn_ms': mean('band_ms'),
            'spi_wait_ms': mean('spi_ms'), 'frames_10s': mean('frames10'),
            'fps': round(sum(fps) / len(fps), 1) if fps else None, 'lcd_lines': len(lcd)}


def check(con, angle, scene, pics):
    cmds, path = SCENES[scene]
    con.cmd('wake')
    con.cmd('rot %g' % angle)
    time.sleep(0.3)
    run_cmds(con, cmds)
    time.sleep(3)
    st = rot_state(con)
    s1 = grab(con, 'shot')
    ps = grab(con, 'pshot')
    s2 = grab(con, 'shot')
    st2 = rot_state(con)
    out = {'angle': angle, 'scene': scene, 'path': path}
    if not (st and s1 and ps and s2 and st2):
        out['error'] = 'no state or no picture'
        return out
    if st['shown'] != st2['shown'] or abs(st['sphi'] - st2['sphi']) > 1e-3:
        out['error'] = 'the orientation or phi changed during the check'
    ref, mask = reference(s1[2], st['shown'], st['sphi'])
    if s1[2].shape != s2[2].shape:
        out['error'] = 'the frame size changed during the check'
        return out
    # the pixels that changed between the two shots (an animation) are not compared: pshot came between them
    ref2, _ = reference(s2[2], st['shown'], st['sphi'])
    still = mask & (ref == ref2)
    mae, bad = compare(ref, ps[2], still)
    mae_all, bad_all = compare(ref, ps[2], mask)
    moved_pct = float((mask & (ref != ref2)).sum() * 100.0 / max(mask.sum(), 1))
    tol = 0.2 if path == 'rhi' else 1.0  # (% of the pixels; the scaled paths: the float rounding at more edges)
    out.update({'phi': st['sphi'], 'shown': hex(st['shown']), 'mae': round(mae, 3), 'bad_pct': round(bad, 3),
                'tolerance_pct': tol, 'moved_pct': round(moved_pct, 2), 'mae_all': round(mae_all, 3),
                'bad_all_pct': round(bad_all, 3), 'pixels': int(still.sum()), 'ok': bad <= tol and 'error' not in out})
    if pics:
        save_png('%s/%s_%g_shot.png' % (pics, scene, angle), s1[2])
        save_png('%s/%s_%g_pshot.png' % (pics, scene, angle), ps[2])
        save_png('%s/%s_%g_ref.png' % (pics, scene, angle), ref)
    return out


def table(rows, checks):
    say('\n%-7s %6s %8s %9s %8s %8s %6s' % ('scene', 'angle', 'phi', 'flush ms', 'turn ms', 'fr/10s', 'fps'))
    for r in rows:
        say('%-7s %6g %8s %9s %8s %8s %6s' % (r['scene'], r['angle'], r['phi'], r['flush_ms'], r['turn_ms'],
                                              r['frames_10s'], r['fps']))
    say('\n%-7s %6s %8s %8s %9s %7s %8s %s' % ('scene', 'angle', 'phi', 'mae', 'bad %', 'tol %', 'moved %',
                                              'result'))
    for c in checks:
        if 'error' in c and 'mae' not in c:
            say('%-7s %6g %s' % (c['scene'], c['angle'], c['error']))
            continue
        say('%-7s %6g %8s %8s %9s %7s %8s %s' % (c['scene'], c['angle'], c['phi'], c['mae'], c['bad_pct'],
                                                 c['tolerance_pct'], c['moved_pct'], 'OK' if c['ok'] else 'FAIL'))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--port', required=True)
    ap.add_argument('--lock', help='an flock file held while the port is open')
    ap.add_argument('--angles', default='0,30,45,90,137')
    ap.add_argument('--scenes', default='MENU,SETUP,FRAME,NAT412')
    ap.add_argument('--secs', type=float, default=22)
    ap.add_argument('--check-angle', type=float, default=30)
    ap.add_argument('--boot', type=float, default=15)
    ap.add_argument('--quick', action='store_true')
    ap.add_argument('--out', help='the JSON result')
    ap.add_argument('--pics', help='a folder for the PNG pictures of the check')
    a = ap.parse_args()
    angles = [float(x) for x in a.angles.split(',')]
    scenes = a.scenes.split(',')
    if a.quick:
        angles, scenes = [0.0, 30.0], ['MENU', 'SETUP']
    lockf = open(a.lock, 'w') if a.lock else None
    if lockf:
        fcntl.flock(lockf, fcntl.LOCK_EX)
    con = Console(a.port)
    rows, checks = [], []
    try:
        say('waiting %g s for the start of the board' % a.boot)
        time.sleep(a.boot)
        con.cmd('quiet 1')
        for ang in angles:
            con.cmd('rot %g' % ang)
            time.sleep(0.3)
            for sc in scenes:
                r = measure(con, ang, sc, a.secs)
                say('%s at %g: phi %s, flush %s ms, %s frames / 10 s, %s fps' % (sc, ang, r['phi'], r['flush_ms'],
                                                                                 r['frames_10s'], r['fps']))
                rows.append(r)
        for sc in scenes:
            c = check(con, a.check_angle, sc, a.pics)
            say('check %s at %g: %s' % (sc, a.check_angle, c))
            checks.append(c)
    finally:
        with contextlib.suppress(Exception):
            con.cmd('rot auto')
            time.sleep(0.3)
            con.cmd('open menu')
            time.sleep(0.8)
            con.cmd('quiet 0')
            time.sleep(0.3)
        con.close()
        if lockf:
            lockf.close()
    table(rows, checks)
    if a.out:
        with open(a.out, 'w') as f:
            json.dump({'runs': rows, 'checks': checks}, f, indent=1)
    return 0 if checks and all(c.get('ok') for c in checks) else 1


if __name__ == '__main__':
    sys.exit(main())
