"""Turns a pixel TTF and the icon drawings into C tables for the toolkit."""
import os
import sys

from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, '..', 'art'))
sys.path.insert(0, os.path.join(here, '..', 'theme'))
from pixelkit import ICONS
from icons2 import ICONS2
import uruk
from palettes import THEMES

ICONS = {**ICONS, **ICONS2}

ttf = '/usr/share/fonts/pc/Px_IBM_CGA.ttf'
font = ImageFont.truetype(ttf, 8)
cps = sorted(c for c in TTFont(ttf).getBestCmap() if 32 <= c < 0xFFFF)
glyphs = {}
for cp in cps:
    im = Image.new('1', (8, 8), 0)
    ImageDraw.Draw(im).text((0, 0), chr(cp), font=font, fill=1)
    glyphs[cp] = [sum(0x80 >> x for x in range(8) if im.getpixel((x, y))) for y in range(8)]

# Hebrew letters are not in this font, so they come from our own.
for ch, h in uruk.HEBREW.items():
    glyphs.setdefault(ord(ch), list(bytes.fromhex(h)))

with open(os.path.join(here, 'font.h'), 'w') as f:
    f.write('/* made by mkfont.py */\nstatic const struct { uint16_t cp; uint8_t g[8]; } zfont[] = {\n')
    for cp in sorted(glyphs):
        f.write('{0x%04X,{%s}},\n' % (cp, ','.join('0x%02X' % b for b in glyphs[cp])))
    f.write('};\nenum { ZFONT_N = %d };\n' % len(glyphs))
    own = uruk.glyphs()
    f.write('static const uint8_t zuruk[94][8] = {\n' + ''.join('{%s},\n' % ','.join('0x%02X' % b for b in own[c]) for c in range(33, 127)) + '};\n')
with open(os.path.join(here, 'icons.h'), 'w') as f:
    f.write('/* made by mkfont.py */\nstatic const struct { const char *name; const char *rows[16]; } zicons[] = {\n')
    for name, rows in ICONS.items():
        assert len(rows) == 16 and all(len(r) == 16 for r in rows), name
        f.write('{"%s",{%s}},\n' % (name, ','.join('"%s"' % r for r in rows)))
    f.write('{0,{0}}\n};\n')
with open(os.path.join(here, 'themes.h'), 'w') as f:
    f.write('/* made by mkfont.py */\nstatic const struct { const char *name, *title, *about; uint32_t ui[16], pic[16], hi[2]; } zthemes[] = {\n')
    for name, t in THEMES.items():
        f.write('{"%s","%s","%s",{%s},{%s},{%s}},\n' % (name, t['title'], t['about'], *(','.join('0x' + h for h in t[k]) for k in ('ui', 'pic', 'hi'))))
    f.write('};\nenum { ZTHEMES = %d };\n' % len(THEMES))
print(len(glyphs), 'glyphs;', [hex(c) for c in cps if c > 0x24ff and c < 0x25a0][:3], 'box drawing' if 0x2554 in glyphs else 'NO BOX')
missing = [c for c in '╔═╗║╚╝░▒▓█▄▀►◄▲▼♪♫♥•←→√π²' if ord(c) not in glyphs]
print('missing:', missing)
