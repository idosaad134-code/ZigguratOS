"""Draws the boot menu: the temple background and a double-line box."""
import os
import sys

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, '..', 'art'))
from pixelkit import *
import wallpaper
from PIL import Image, ImageDraw, ImageFont

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
FONT = ImageFont.truetype('/usr/share/fonts/pc/Px_IBM_CGA.ttf', 8)


def word(cv, x, y, s, cols, k):
    for n, ch in enumerate(s):
        im = Image.new('1', (8, 8), 0)
        ImageDraw.Draw(im).text((0, 0), ch, font=FONT, fill=1)
        for shadow in (1, 0):
            for j in range(8):
                for i in range(8):
                    if im.getpixel((i, j)):
                        cv.rect(x + (n * 8 + i) * k + shadow * 2, y + j * k + shadow * 2, k, k, BLACK if shadow else cols[n % len(cols)])


cv = wallpaper.draw()
word(cv, (960 - 10 * 8 * 5) // 2, 44, 'ZigguratOS', (LRED, YELLOW, LGREEN, LCYAN, WHITE, LPURPLE), 5)
cv.save(os.path.join(out, 'back.png'), 2)

S = 2
for name, cw, ch in (('n', 8, 8), ('s', 8, 8), ('w', 8, 8), ('e', 8, 8), ('nw', 8, 8), ('ne', 8, 8), ('sw', 8, 8), ('se', 8, 8), ('c', 8, 8)):
    im = Image.new('RGB', (8, 8), PAL[WHITE])
    g = {'n': '═', 's': '═', 'w': '║', 'e': '║', 'nw': '╔', 'ne': '╗', 'sw': '╚', 'se': '╝'}.get(name)
    if g:
        ImageDraw.Draw(im).fontmode = '1'
        d = ImageDraw.Draw(im)
        d.fontmode = '1'
        d.text((0, 0), g, font=FONT, fill=PAL[PURPLE])
    im.resize((8 * S, 8 * S), Image.NEAREST).save(os.path.join(out, 'box_%s.png' % name))
Image.new('RGB', (8, 8), PAL[YELLOW]).save(os.path.join(out, 'sel_c.png'))
