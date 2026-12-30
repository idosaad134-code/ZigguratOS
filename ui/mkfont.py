"""Turns a pixel TTF and the icon drawings into C tables for the toolkit."""
import os
import sys

from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, '..', 'art'))
from pixelkit import ICONS

ttf = '/usr/share/fonts/pc/Px_IBM_CGA.ttf'
font = ImageFont.truetype(ttf, 8)
cps = sorted(c for c in TTFont(ttf).getBestCmap() if 32 <= c < 0xFFFF)
glyphs = {}
for cp in cps:
    im = Image.new('1', (8, 8), 0)
    ImageDraw.Draw(im).text((0, 0), chr(cp), font=font, fill=1)
    glyphs[cp] = [sum(0x80 >> x for x in range(8) if im.getpixel((x, y))) for y in range(8)]

# Hebrew letters are not in this font, so here is a hand-drawn set.
HEBREW = {
    'א': '46662c3834664600', 'ב': '7e06060606067f00', 'ג': '3c0c0c0c1c366600', 'ד': '7f06060606060600',
    'ה': '7e06066666666600', 'ו': '3818181818181800', 'ז': '3e08181818181800', 'ח': '7e66666666666600',
    'ט': '6e76666666663c00', 'י': '3818100000000000', 'ך': '7e06060606060606', 'כ': '7c06060606067c00',
    'ל': '60607e06060c1800', 'ם': '7e66666666667e00', 'מ': '5e7666666666 6e00'.replace(' ', ''), 'ן': '3818181818181818',
    'נ': '3c0c0c0c0c0c7c00', 'ס': '7e66666666663c00', 'ע': '66666666361c7800', 'ף': '7e66667606060606',
    'פ': '7e66667606067e00', 'ץ': '6666663c30303030', 'צ': '6666361c0c067e00', 'ק': '7e06066666646060',
    'ר': '7c06060606060600', 'ש': '6b6b6b6b6b6b7f00', 'ת': '7e36363636367600',
}
for ch, h in HEBREW.items():
    glyphs.setdefault(ord(ch), list(bytes.fromhex(h)))

with open(os.path.join(here, 'font.h'), 'w') as f:
    f.write('/* made by mkfont.py */\nstatic const struct { uint16_t cp; uint8_t g[8]; } zfont[] = {\n')
    for cp in sorted(glyphs):
        f.write('{0x%04X,{%s}},\n' % (cp, ','.join('0x%02X' % b for b in glyphs[cp])))
    f.write('};\nenum { ZFONT_N = %d };\n' % len(glyphs))
with open(os.path.join(here, 'icons.h'), 'w') as f:
    f.write('/* made by mkfont.py */\nstatic const struct { const char *name; const char *rows[16]; } zicons[] = {\n')
    for name, rows in ICONS.items():
        assert len(rows) == 16 and all(len(r) == 16 for r in rows), name
        f.write('{"%s",{%s}},\n' % (name, ','.join('"%s"' % r for r in rows)))
    f.write('{0,{0}}\n};\n')
print(len(glyphs), 'glyphs;', [hex(c) for c in cps if c > 0x24ff and c < 0x25a0][:3], 'box drawing' if 0x2554 in glyphs else 'NO BOX')
missing = [c for c in '╔═╗║╚╝░▒▓█▄▀►◄▲▼♪♫♥•←→√π²' if ord(c) not in glyphs]
print('missing:', missing)
