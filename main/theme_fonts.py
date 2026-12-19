"""THEME FONTS: the faces of the theme AMOLED NERO (main/theme.c) as 4-bit alpha atlases.

Lato for the text of the system screens, JetBrains Mono for the figures (the clock digits, the numbers). The tool
writes main/theme_font.inc (the made file of the theme; do not edit it by hand):
  TL_*  Lato, kfont_t (tfn/kfont.h): one face for each system face of the Rubik set (KF_LABEL .. KF_TITLE), with the
        same height of the capitals, so that a page keeps its layout. ASCII and Latin-1 (U+0020..U+00FF).
  TN_*  JetBrains Mono, kfont_t: the figures in the same five sizes (digits and a few signs).
  TM_*  JetBrains Mono, mfont_t (tfn/mfont.h): the big figures of STANDBY (the sizes of the Inter faces SB_*).

Usage:
  python main/theme_fonts.py <Lato folder> <JetBrains Mono folder> [--out main/theme_font.inc]

<Lato folder> has Lato-Regular.ttf, Lato-Semibold.ttf and Lato-Bold.ttf (Lato 2.015, https://www.latofonts.com, SIL Open Font License
1.1: docs/licenses/Lato-OFL.txt; the Debian package fonts-lato). <JetBrains Mono folder> has JetBrainsMono-Medium.ttf
and JetBrainsMono-SemiBold.ttf (fonts/ttf of the release v2.304, https://github.com/JetBrains/JetBrainsMono, SIL Open
Font License 1.1: docs/licenses/JetBrainsMono-OFL.txt). The font files do not go into the repo. Needs Pillow.
"""
import argparse
import os

from PIL import ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = 'main/theme_fonts.py'
LATIN1 = [chr(c) for c in range(32, 127)] + [chr(c) for c in range(160, 256)]
DIGITS = list('0123456789')
FIGURES = DIGITS + list(' %+-.,:/')
# the five system faces: (the suffix, the height of the capitals of the Rubik face, and its asc and line fields
# (keeper_font.inc: the layouts of the pages use them), the Lato weight)
FACES = [
    ('LABEL', 9, 13, 17, 'Semibold'),
    ('NAME', 12, 15, 19, 'Regular'),
    ('TEXT', 13, 17, 22, 'Bold'),
    ('BIG', 17, 23, 29, 'Bold'),
    ('TITLE', 25, 34, 43, 'Bold'),
]
# the big figures of STANDBY: (C name, the height of the digits and the line of the Inter face (sb_fonts.inc), the
# characters)
SB_VALUE = DIGITS + list(':-+% \xb0')
MONO_BIG = [
    ('TM_T', 71, 129, DIGITS + list(':-')),  # the big time (SB_T)
    ('TM_V', 32, 59, SB_VALUE),  # the values of the slots (SB_V)
    ('TM_S', 19, 36, SB_VALUE),  # the small values (SB_S)
]


def a4_pack(vals):
    b = bytearray()
    for i in range(0, len(vals), 2):
        lo = vals[i] >> 4
        hi = (vals[i + 1] >> 4) if i + 1 < len(vals) else 0
        b.append(lo | (hi << 4))
    return b


def sized(ttf, cap, probe):
    """The font of the file at the pixel size whose height of the probe letter is cap px."""
    size = cap
    for _ in range(40):
        f = ImageFont.truetype(ttf, size, layout_engine=ImageFont.Layout.BASIC)
        bb = f.getbbox(probe)
        h = bb[3] - bb[1]
        if h == cap:
            return f
        size += 1 if h < cap else -1
        if size < 4:
            break
    return f


def atlas(f, chars, tab_digits):
    """(glyphs, data, the height of the capitals): the glyphs in the order of the code (a binary search finds them)."""
    asc, _ = f.getmetrics()
    tab = max(f.getlength(d) for d in DIGITS)
    glyphs, data = [], bytearray()
    for ch in sorted(set(chars), key=ord):
        mask, (ox, oy) = f.getmask2(ch, mode='L')
        w, h = mask.size
        adv = f.getlength(ch)
        if tab_digits and ch in DIGITS:
            ox += int(round((tab - adv) / 2))
            adv = tab
        vals = list(mask) if w * h else []
        off = len(data)
        data += a4_pack(vals)
        a4 = int(round(adv * 4))
        assert a4 < 256 and w < 256 and h < 256 and -128 <= oy - asc < 128, (ch, a4, w, oy - asc)
        glyphs.append((ord(ch), a4, ox, oy - asc, w, h, off))
    return glyphs, data


def emit(out, cname, ctype, f, chars, asc, line, tab_digits):
    glyphs, data = atlas(f, chars, tab_digits)
    gtype = 'kglyph_t' if ctype == 'kfont_t' else 'mglyph_t'
    out.append('static const uint8_t %s_A4[%d] = {' % (cname, len(data)))
    for k in range(0, len(data), 40):
        out.append(','.join(str(x) for x in data[k:k + 40]) + ',')
    out.append('};')
    out.append('static const %s %s_G[%d] = {' % (gtype, cname, len(glyphs)))
    for g in glyphs:
        out.append('    {%d, %d, %d, %d, %d, %d, %d},' % g)
    out.append('};')
    out.append('static const %s %s = {%d, %d, %d, %s_G, %s_A4};' % (ctype, cname, asc, line, len(glyphs), cname,
                                                                  cname))
    return len(data) + 12 * len(glyphs)


def build(lato, jbm):
    out = ['// The faces of the theme AMOLED NERO (made by %s; do not edit).' % TOOL,
           '// Lato, Copyright 2010-2015 Lukasz Dziedzic: SIL Open Font License 1.1 (docs/licenses/Lato-OFL.txt).',
           '// JetBrains Mono, Copyright 2020 The JetBrains Mono Project Authors: SIL Open Font License 1.1',
           '// (docs/licenses/JetBrainsMono-OFL.txt). Latin-1 code points; the byte 0xB0 of the figures is the degree.']
    total = 0
    for suffix, cap, asc, line, weight in FACES:
        f = sized(os.path.join(lato, 'Lato-%s.ttf' % weight), cap, 'H')
        total += emit(out, 'TL_' + suffix, 'kfont_t', f, LATIN1, asc, line, True)
    for suffix, cap, asc, line, _ in FACES:
        f = sized(os.path.join(jbm, 'JetBrainsMono-SemiBold.ttf'), cap, '0')
        total += emit(out, 'TN_' + suffix, 'kfont_t', f, FIGURES, asc, line, False)
    for cname, cap, line, chars in MONO_BIG:
        f = sized(os.path.join(jbm, 'JetBrainsMono-Medium.ttf'), cap, '0')
        total += emit(out, cname, 'mfont_t', f, chars, cap, line, False)
    return '\n'.join(out) + '\n', total


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('lato', help='the folder of Lato-Regular.ttf, Lato-Semibold.ttf and Lato-Bold.ttf')
    p.add_argument('jbm', help='the folder of JetBrainsMono-Medium.ttf and JetBrainsMono-SemiBold.ttf')
    p.add_argument('--out', default=os.path.join(HERE, 'theme_font.inc'), help='the made file')
    a = p.parse_args()
    text, total = build(a.lato, a.jbm)
    with open(a.out, 'wb') as h:
        h.write(text.encode('ascii'))
    print('%s: %d bytes of glyph data and tables' % (a.out, total))


if __name__ == '__main__':
    main()
