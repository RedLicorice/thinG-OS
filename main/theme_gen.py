"""THEME GEN: the palette of the theme AMOLED NERO (main/theme.c) from the colour tokens of Minerva.

The tokens are third_party/minerva_theme/palette.json, the look "amoled" of tools/theme/palette.json of the Minerva
project: the one source of the colours. This tool makes the C table of the palette from it at build time
(main/CMakeLists.txt and simulator/build.py run it); nobody copies a colour by hand.

  python main/theme_gen.py --out <file>          write the palette table (theme_pal.inc) from the copy
  python main/theme_gen.py --sync <Minerva dir>  copy the look from a Minerva checkout into the copy,
                                                 and write its commit into third_party/minerva_theme/README.md

The roles of the table are the names THEME_R_* of tfn/theme.h. A role is a token of the look "amoled" (its "glass",
"extras" or "roles" block), or a token over another one at an alpha of the glass recipe of Minerva
(gnome-phone/libneo/neo-glass.css and tools/build/theme/phosh-glass.css: the alphas live in those sheets, not in
palette.json). The panel has no blur: a glass colour is its mix over the black base, made once here. DIM is the
always-on variant of each role (the standby at night): the same hue at DIM_K of the light.
Python 3.8 or later, the standard library only.
"""
import argparse
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
COPY = os.path.join(ROOT, 'third_party', 'minerva_theme', 'palette.json')
HEADER = os.path.join(HERE, 'tfn', 'theme.h')
README = os.path.join(ROOT, 'third_party', 'minerva_theme', 'README.md')
LOOK = 'amoled'
BLOCKS = ('title', 'extras', 'roles', 'glass')  # the parts of the look that the copy has
DIM_K = 0.42  # the light of the always-on variant (an AMOLED pixel at 42 %: less light, less wear)

# (the role, the token, the alpha over the base or None, the base token). A token is "block.name" of the look.
ROLES = [
    ('BG', 'glass.bg', None, None),  # the black base: the pixels are off
    ('FLOAT', 'glass.float', None, None),  # a sheet over the content (the settings panel, a dialog)
    ('CARD', 'glass.white', 'extras.card_alpha', 'glass.bg'),  # .neo-card: white .06
    ('CARD_HI', 'glass.white', 0.13, 'glass.bg'),  # button:active .13 (a button, a key, a switch that is off)
    ('PRESS', 'glass.white', 0.20, 'glass.bg'),  # phosh-quick-setting:active .20 (under a finger)
    ('STROKE', 'glass.stroke', None, 'glass.bg'),  # the 1 px edge of glass (white .15 on AMOLED)
    ('RIM', 'glass.white', 0.16, 'glass.bg'),  # inset 0 1px 0 white .16: the lit top rim of a lens
    ('TEXT', 'glass.text', None, None),
    ('TEXT_2', 'glass.text_2', None, None),
    ('GOLD', 'glass.gold', None, None),  # what is on, what acts
    ('GOLD_HI', 'extras.gold_hi', None, None),
    ('GOLD_TOP', 'glass.gold', 0.40, 'glass.bg'),  # gold glass: the 170 degree gradient .40 / .18 (60 %) / .26
    ('GOLD_MID', 'glass.gold', 0.18, 'glass.bg'),
    ('GOLD_BOT', 'glass.gold', 0.26, 'glass.bg'),
    ('GOLD_EDGE', 'glass.gold', 0.55, 'glass.bg'),  # border: 1px solid gold .55
    ('GOLD_RIM', 'glass.white', 0.33, 'glass.bg'),  # inset 0 1px 0 white .33 on gold glass
    ('TRACK', 'glass.white', 0.10, 'glass.bg'),  # scale trough: white .10
    ('FILL', 'glass.gold', 0.70, 'glass.bg'),  # scale highlight: gold .70
    ('WHITE', 'glass.white', None, None),  # a knob, the text on gold glass
    ('ON_SOLID', 'glass.on_solid', None, None),  # the text on a solid gold fill
    ('LINK', 'glass.link', None, None),
    ('LAPIS', 'glass.lapis', None, None),
    ('OK', 'glass.ok', None, None),
    ('WARN', 'glass.warn', None, None),
    ('BAD', 'glass.bad', None, None),
    ('BAD_BG', 'roles.error_container', None, None),  # a box that can lose data, armed
    ('SCRIM', 'extras.scrim', None, None),  # under a sheet, when there is no picture of the app
]


def parse(v):
    """(r, g, b, a) of '#rrggbb' or 'rgba(r, g, b, a)'."""
    if isinstance(v, (int, float)):
        return float(v)
    v = v.strip()
    m = re.fullmatch(r'#([0-9a-fA-F]{6})', v)
    if m:
        n = int(m.group(1), 16)
        return (n >> 16, (n >> 8) & 255, n & 255, 1.0)
    m = re.fullmatch(r'rgba\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*([\d.]+)\s*\)', v)
    if m:
        return (int(m.group(1)), int(m.group(2)), int(m.group(3)), float(m.group(4)))
    raise ValueError('not a colour: %r' % v)


def token(look, name):
    block, key = name.split('.')
    return parse(look[block][key])


def over(fg, alpha, bg):
    return tuple(int(round(fg[i] * alpha + bg[i] * (1 - alpha))) for i in range(3))


def snap565(c):
    """The nearest RGB565 colour (rgb() of tfn/gfx.h cuts the low bits: a dark grey gets a green cast). A grey stays
    a grey: its three parts get one step of 8."""
    if c[0] == c[1] == c[2]:
        v = min(248, int(round(c[0] / 8.0)) * 8)
        return (v, v, v)
    return (min(248, int(round(c[0] / 8.0)) * 8), min(252, int(round(c[1] / 4.0)) * 4),
            min(248, int(round(c[2] / 8.0)) * 8))


def role_rgb(look, tok, alpha, base):
    c = token(look, tok)
    if base is None:
        return c[:3]
    a = c[3] if alpha is None else (token(look, alpha) if isinstance(alpha, str) else alpha)
    return over(c, a, token(look, base))


def table(path):
    with open(path, encoding='utf-8') as f:
        look = json.load(f)['looks'][LOOK]
    rows = []
    for name, tok, alpha, base in ROLES:
        full = role_rgb(look, tok, alpha, base)
        rgb = snap565(full)
        dim = snap565(tuple(int(round(x * DIM_K)) for x in full))
        how = tok if base is None else '%s at %s over %s' % (tok, alpha if alpha is not None else 'its alpha', base)
        rows.append((name, rgb, dim, how))
    return look.get('title', LOOK), rows


def header_roles():
    """The names of the roles in THEME_ROLES of tfn/theme.h, in their order."""
    with open(HEADER, encoding='utf-8') as f:
        text = f.read()
    body = text[text.index('#define THEME_ROLES(X)'):]
    body = body[:body.index('// clang-format on')]
    return re.findall(r'\bX\((\w+),', body)


def inc_text(path):
    title, rows = table(path)
    want, have = header_roles(), [r[0] for r in ROLES]
    if want != have:
        raise SystemExit('theme_gen.py: the roles of tfn/theme.h (%s) and of ROLES (%s) are not the same'
                         % (' '.join(want), ' '.join(have)))
    out = ['// The palette of the theme AMOLED NERO (made by main/theme_gen.py from third_party/minerva_theme/'
           'palette.json,',
           '// the look "%s", %s; do not edit). 0xRRGGBB for each role THEME_R_* of tfn/theme.h.' % (LOOK, title)]
    for tab, k in (('THEME_PAL_NERO', 1), ('THEME_PAL_NERO_DIM', 2)):
        out.append('static const uint32_t %s[THEME_R_N] = {' % tab)
        for r in rows:
            out.append('    [THEME_R_%s] = 0x%02X%02X%02X,  // %s' % ((r[0],) + r[k] + (r[3],)))
        out.append('};')
    return '\n'.join(out) + '\n'


def sync(minerva):
    src = os.path.join(minerva, 'tools', 'theme', 'palette.json')
    with open(src, encoding='utf-8') as f:
        look = json.load(f)['looks'][LOOK]
    with open(COPY, 'w', encoding='utf-8', newline='\n') as f:
        json.dump({'looks': {LOOK: {k: look[k] for k in BLOCKS}}}, f, indent=1, ensure_ascii=False)
        f.write('\n')
    rev = subprocess.run(['git', '-C', minerva, 'log', '-1', '--format=%H', '--', 'tools/theme/palette.json'],
                         capture_output=True, text=True).stdout.strip() or 'unknown'
    with open(README, encoding='utf-8') as f:
        text = f.read()
    text = re.sub(r'(?m)^- \*\*Commit:\*\* .*$', '- **Commit:** `%s`' % rev, text)
    with open(README, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)
    print('palette.json: copied from %s (commit %s)' % (src, rev))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--out', help='write the palette table to this file (only when its text changes)')
    p.add_argument('--palette', default=COPY, help='the palette file (default: the copy in third_party)')
    p.add_argument('--sync', metavar='MINERVA_DIR', help='copy the palette of a Minerva checkout first')
    a = p.parse_args()
    if a.sync:
        sync(a.sync)
    if a.out:
        text = inc_text(a.palette)
        old = None
        if os.path.exists(a.out):
            with open(a.out, encoding='utf-8') as f:
                old = f.read()
        if old != text:
            os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
            with open(a.out, 'w', encoding='utf-8', newline='\n') as f:
                f.write(text)
    if not a.sync and not a.out:
        sys.stdout.write(inc_text(a.palette))


if __name__ == '__main__':
    main()
