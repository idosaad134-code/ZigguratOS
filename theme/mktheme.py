"""Draws the window borders, buttons, icons and cursors at 2x, 3x and 4x pixel size."""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, '..', 'art'))
from pixelkit import ICONS, PAL
from icons2 import ICONS2
from palettes import THEMES, rgb

ICONS = {**ICONS, **ICONS2}

OUT = sys.argv[1]
FONT = ImageFont.truetype('/usr/share/fonts/pc/Px_IBM_CGA.ttf', 8)
BLACK, BLUE, RED, WHITE, YELLOW, DGRAY, LGRAY, PURPLE = 0, 1, 4, 15, 14, 8, 7, 5
NONE = None
HBG, HFG, SHADE = 16, 17, 18         # chosen button: background and text; window shadow
TITLE_H, CELL, SHADOW = 10, 8, 5     # keep the shadow solid: a dotted one means thousands of pieces, and that freezes simple graphics drivers


class Pix:
    def __init__(self, w, h, fill=NONE):
        self.w, self.h = w, h
        self.p = [[fill] * w for _ in range(h)]

    def glyph(self, ch, x, y, fg):
        im = Image.new('1', (8, 8), 0)
        ImageDraw.Draw(im).text((0, 0), ch, font=FONT, fill=1)
        for j in range(8):
            for i in range(8):
                if im.getpixel((i, j)) and 0 <= y + j < self.h and 0 <= x + i < self.w:
                    self.p[y + j][x + i] = fg

    def rect(self, x, y, w, h, c):
        for j in range(max(0, y), min(self.h, y + h)):
            for i in range(max(0, x), min(self.w, x + w)):
                self.p[j][i] = c

    def shade(self, x, y, w, h):
        for j in range(y, y + h):
            for i in range(x, x + w):
                self.p[j][i] = SHADE

    def stretch_rows(self, top, bottom):
        """Repeat the first and last glyph rows outward so lines reach the edges."""
        for j in range(top):
            self.p[j] = list(self.p[top])
        for j in range(bottom, self.h):
            self.p[j] = list(self.p[bottom - 1])

    def xpm(self, path, s, pal=PAL):
        used = sorted({c for r in self.p for c in r if c is not NONE})
        key = {c: 'abcdefghijklmnopqrs'[c] for c in used}
        key[NONE] = ' '
        rows = []
        for r in self.p:
            line = ''.join(key[c] * s for c in r)
            rows += [line] * s
        out = ['/* XPM */', 'static char *x[] = {', '"%d %d %d 1",' % (self.w * s, self.h * s, len(used) + 1), '"  c None",']
        out += ['"%s c #%02X%02X%02X",' % ((key[c],) + tuple(pal[c])) for c in used]
        out += ['"%s"%s' % (l, ',' if i < len(rows) - 1 else '') for i, l in enumerate(rows)] + ['};', '']
        with open(path, 'w') as f:
            f.write('\n'.join(out))


def borders(folder, s, t):
    ui = [rgb(h) for h in t['ui']]
    pal = ui + [rgb(h) for h in t['hi']] + [rgb(t['pic'][0])]
    hexa = lambda c: '#%02X%02X%02X' % tuple(ui[c])
    os.makedirs(folder, exist_ok=True)

    def save(p, name):
        p.xpm(os.path.join(folder, name + '.xpm'), s, pal)

    for state, g, edge in (('active', '╔═╗║╚╝', BLUE), ('inactive', '┌─┐│└┘', BLUE)):
        tl, hz, tr, vt, bl, br = g
        # title row: the top border line runs through the middle of it
        for n in (1, 5):
            p = Pix(CELL, TITLE_H, WHITE)
            p.glyph(hz, 0, 1, edge)
            save(p, 'title-%d-%s' % (n, state))
        lab = BLUE if state == 'active' else WHITE
        for n in (2, 4):
            p = Pix(CELL, TITLE_H, WHITE)
            p.rect(0, 1, CELL, 8, lab)
            save(p, 'title-%d-%s' % (n, state))
        p = Pix(CELL, TITLE_H, WHITE)
        p.rect(0, 1, CELL, 8, lab)
        save(p, 'title-3-' + state)
        for name, ch, wide in (('top-left', tl, CELL), ('top-right', tr, CELL + SHADOW)):
            p = Pix(wide, TITLE_H)
            p.rect(0, 0, CELL, TITLE_H, WHITE)
            p.glyph(ch, 0, 1, edge)
            p.p[TITLE_H - 1] = list(p.p[TITLE_H - 2])
            save(p, name + '-' + state)
        p = Pix(CELL, CELL, WHITE)
        p.glyph(vt, 0, 0, edge)
        save(p, 'left-' + state)
        p = Pix(CELL + SHADOW, CELL)
        p.rect(0, 0, CELL, CELL, WHITE)
        p.glyph(vt, 0, 0, edge)
        p.shade(CELL, 0, SHADOW, CELL)
        save(p, 'right-' + state)
        p = Pix(CELL, CELL + SHADOW)
        p.rect(0, 0, CELL, CELL, WHITE)
        p.glyph(hz, 0, 0, edge)
        p.shade(0, CELL, CELL, SHADOW)
        save(p, 'bottom-' + state)
        p = Pix(CELL, CELL + SHADOW)
        p.shade(SHADOW, CELL, CELL - SHADOW, SHADOW)
        p.rect(0, 0, CELL, CELL, WHITE)
        p.glyph(bl, 0, 0, edge)
        save(p, 'bottom-left-' + state)
        p = Pix(CELL + SHADOW, CELL + SHADOW, SHADE)
        p.rect(0, 0, CELL, CELL, WHITE)
        p.glyph(br, 0, 0, edge)
        save(p, 'bottom-right-' + state)

    def btn(name, ch, col):
        for state, fg, bg in (('active', col, WHITE), ('inactive', DGRAY if col != RED else RED, WHITE),
                              ('prelight', HFG, HBG), ('pressed', WHITE, RED)):
            p = Pix(CELL * 3, TITLE_H, WHITE)
            p.rect(0, 1, CELL * 3, 8, bg)
            for i, c in enumerate('[' + ch + ']'):
                p.glyph(c, i * 8, 1, fg)
            save(p, name + '-' + state)

    btn('close', 'X', RED)
    btn('hide', '_', BLUE)
    btn('maximize', '▲', BLUE)
    btn('maximize-toggled', '▼', BLUE)
    btn('menu', '≡', BLUE)
    with open(os.path.join(folder, 'themerc'), 'w') as f:
        f.write('\n'.join((
            'active_text_color=' + hexa(WHITE), 'inactive_text_color=' + hexa(BLUE), 'title_shadow_active=false', 'title_shadow_inactive=false',
            'full_width_title=false', 'title_alignment=center', 'title_horizontal_offset=0',
            'title_vertical_offset_active=0', 'title_vertical_offset_inactive=0', 'button_offset=%d' % (CELL * s),
            'button_spacing=0', 'maximized_offset=0', 'show_app_icon=false', '')))


def icons(folder):
    for key in ICONS:
        name = 'ziggurat-' + key
        im = Image.new('RGBA', (16, 16), (0, 0, 0, 0))
        for y, row in enumerate(ICONS[key]):
            for x, ch in enumerate(row):
                if ch != '.':
                    im.putpixel((x, y), PAL[int(ch, 16)] + (255,))
        for size in (16, 32, 48, 64, 128):
            d = os.path.join(folder, '%dx%d' % (size, size), 'apps')
            os.makedirs(d, exist_ok=True)
            im.resize((size, size), Image.NEAREST).save(os.path.join(d, name + '.png'))
        d = os.path.join(OUT, 'usr/local/share/ziggurat/icons')
        os.makedirs(d, exist_ok=True)
        p = Pix(16, 16)
        for y, row in enumerate(ICONS[key]):
            for x, ch in enumerate(row):
                if ch != '.':
                    p.p[y][x] = int(ch, 16)
        p.xpm(os.path.join(d, key + '.xpm'), 3)


ARROW = """
#...............
##..............
#o#.............
#oo#............
#ooo#...........
#oooo#..........
#ooooo#.........
#oooooo#........
#ooooooo#.......
#oooo####.......
#oo#oo#.........
#o#.#oo#........
##..#oo#........
.....##.........
................
................"""
HAND = """
.....##.........
....#oo#........
....#oo#........
....#oo#........
....#oo###......
....#oo#oo###...
.##.#oo#oo#oo#..
#oo##oooooooo#..
#ooo#oooooooo#..
.#oooooooooo#...
.#oooooooooo#...
..#ooooooooo#...
..#oooooooo#....
...#ooooooo#....
...#########....
................"""
BEAM = """
.###.###........
.#oo#oo#........
.###o###........
...#o#..........
...#o#..........
...#o#..........
...#o#..........
...#o#..........
...#o#..........
...#o#..........
...#o#..........
...#o#..........
.###o###........
.#oo#oo#........
.###.###........
................"""
WAIT = """
.###########....
.#ooooooooo#....
.###########....
..#yyyyyyy#.....
..#yyyyyyy#.....
...#yyyyy#......
....#yyy#.......
.....#y#........
....#oyo#.......
...#ooyoo#......
..#oooyooo#.....
..#ooyyyoo#.....
.###########....
.#ooooooooo#....
.###########....
................"""
MOVE = """
.......##.......
......#oo#......
.....#oooo#.....
....###oo###....
...#..#oo#..#...
..#o###oo###o#..
.#ooooooooooooo.
#oooooooooooooo#
#oooooooooooooo#
.#oooooooooooo#.
..#o###oo###o#..
...#..#oo#..#...
....###oo###....
.....#oooo#.....
......#oo#......
.......##......."""


def cursor_images(art, hot):
    rows = art.strip().splitlines()
    col = {'#': (0, 0, 0, 255), 'o': (255, 255, 255, 255), 'y': (255, 255, 85, 255)}
    im = Image.new('RGBA', (16, 16), (0, 0, 0, 0))
    for y, r in enumerate(rows):
        for x, ch in enumerate(r[:16]):
            if ch in col:
                im.putpixel((x, y), col[ch])
    return [(im.resize((16 * s, 16 * s), Image.NEAREST), hot[0] * s, hot[1] * s, 16 * s) for s in (2, 3, 4)]


def xcursor(path, images):
    """Writes the X11 cursor file format directly."""
    import struct
    head = 16 + 12 * len(images)
    toc, body = b'', b''
    for im, hx, hy, nominal in images:
        w, h = im.size
        toc += struct.pack('<III', 0xFFFD0002, nominal, head + len(body))
        body += struct.pack('<IIIIIIIII', 36, 0xFFFD0002, nominal, 1, w, h, hx, hy, 0)
        body += b''.join(struct.pack('<I', a << 24 | r << 16 | g << 8 | b if a else 0) for r, g, b, a in im.getdata())
    with open(path, 'wb') as f:
        f.write(b'Xcur' + struct.pack('<III', 16, 0x10000, len(images)) + toc + body)


def rotate(art, turn):
    rows = [r.ljust(16, '.')[:16] for r in art.strip().splitlines()]
    im = Image.new('L', (16, 16))
    for y, r in enumerate(rows):
        for x, ch in enumerate(r):
            im.putpixel((x, y), ord(ch))
    im = im.transpose(turn)
    return '\n'.join(''.join(chr(im.getpixel((x, y))) for x in range(16)) for y in range(16))


V_RESIZE = """
.......##.......
......#oo#......
.....#oooo#.....
....#oooooo#....
....###oo###....
......#oo#......
......#oo#......
......#oo#......
......#oo#......
......#oo#......
......#oo#......
....###oo###....
....#oooooo#....
.....#oooo#.....
......#oo#......
.......##......."""
D_RESIZE = """
########........
#oooooo#........
#ooooo#.........
#oooo#..........
#ooooo#.........
#oo#ooo#........
#o#.#ooo#.......
##...#ooo#...##.
......#ooo#.#o#.
.......#ooo#oo#.
........#ooooo#.
.........#oooo#.
........#ooooo#.
.......#oooooo#.
.......########.
................"""


def cursors(folder):
    d = os.path.join(folder, 'cursors')
    os.makedirs(d, exist_ok=True)
    h_resize = rotate(V_RESIZE, Image.Transpose.ROTATE_90)
    d2 = rotate(D_RESIZE, Image.Transpose.FLIP_LEFT_RIGHT)
    sets = {
        (ARROW, (0, 0)): 'default left_ptr arrow top_left_arrow context-menu copy alias progress left_ptr_watch no-drop',
        (HAND, (5, 0)): 'pointer hand hand1 hand2 grab openhand pointing_hand',
        (BEAM, (4, 7)): 'text xterm ibeam vertical-text',
        (WAIT, (6, 7)): 'wait watch',
        (MOVE, (7, 7)): 'move fleur all-scroll grabbing closedhand size_all dnd-move',
        (V_RESIZE, (7, 7)): 'ns-resize n-resize s-resize top_side bottom_side sb_v_double_arrow v_double_arrow size_ver row-resize',
        (h_resize, (7, 7)): 'ew-resize e-resize w-resize left_side right_side sb_h_double_arrow h_double_arrow size_hor col-resize',
        (D_RESIZE, (7, 7)): 'nwse-resize nw-resize se-resize top_left_corner bottom_right_corner size_fdiag',
        (d2, (8, 7)): 'nesw-resize ne-resize sw-resize top_right_corner bottom_left_corner size_bdiag',
    }
    for (art, hot), names in sets.items():
        first, *rest = names.split()
        xcursor(os.path.join(d, first), cursor_images(art, hot))
        for n in rest:
            p = os.path.join(d, n)
            if os.path.lexists(p):
                os.remove(p)
            os.symlink(first, p)
    with open(os.path.join(folder, 'index.theme'), 'w') as f:
        f.write('[Icon Theme]\nName=Ziggurat\nInherits=Adwaita\n')


share = os.path.join(OUT, 'usr/local/share/ziggurat')
os.makedirs(share, exist_ok=True)
with open(os.path.join(share, 'themes'), 'w') as f:        # for the recolour script
    for name, t in THEMES.items():
        f.write(' '.join([name] + t['ui'] + list(t['hi'])) + '\n')
        for s in (2, 3, 4):
            borders(os.path.join(OUT, 'usr/share/themes/Ziggurat-%s-%d/xfwm4' % (name, s)), s, t)
icons(os.path.join(OUT, 'usr/share/icons/hicolor'))
cursors(os.path.join(OUT, 'usr/share/icons/Ziggurat'))
print('theme written to', OUT)
