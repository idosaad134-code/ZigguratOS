"""Tiny 16-colour drawing kit (standard library only).

The boot menu picture, the icons and the window borders all come from here.
"""
import struct
import zlib

# The classic 16 VGA colours.
PAL = [
    (0x00, 0x00, 0x00), (0x00, 0x00, 0xAA), (0x00, 0xAA, 0x00), (0x00, 0xAA, 0xAA),
    (0xAA, 0x00, 0x00), (0xAA, 0x00, 0xAA), (0xAA, 0x55, 0x00), (0xAA, 0xAA, 0xAA),
    (0x55, 0x55, 0x55), (0x55, 0x55, 0xFF), (0x55, 0xFF, 0x55), (0x55, 0xFF, 0xFF),
    (0xFF, 0x55, 0x55), (0xFF, 0x55, 0xFF), (0xFF, 0xFF, 0x55), (0xFF, 0xFF, 0xFF),
]
(BLACK, BLUE, GREEN, CYAN, RED, PURPLE, BROWN, LGRAY,
 DGRAY, LBLUE, LGREEN, LCYAN, LRED, LPURPLE, YELLOW, WHITE) = range(16)

BAYER = [
    [0, 32, 8, 40, 2, 34, 10, 42], [48, 16, 56, 24, 50, 18, 58, 26],
    [12, 44, 4, 36, 14, 46, 6, 38], [60, 28, 52, 20, 62, 30, 54, 22],
    [3, 35, 11, 43, 1, 33, 9, 41], [51, 19, 59, 27, 49, 17, 57, 25],
    [15, 47, 7, 39, 13, 45, 5, 37], [63, 31, 55, 23, 61, 29, 53, 21],
]


def dither(x, y, a, b, t):
    """Colour b with probability t, else a, using an ordered pattern."""
    return b if t * 64 > BAYER[y & 7][x & 7] else a


def gradient(x, y, stops, t):
    """stops: [(position, colour), ...] with positions rising from 0 to 1."""
    if t <= stops[0][0]:
        return stops[0][1]
    for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
        if t <= p1:
            return dither(x, y, c0, c1, (t - p0) / (p1 - p0))
    return stops[-1][1]


class Canvas:
    def __init__(self, w, h, fill=BLACK):
        self.w, self.h = w, h
        self.px = bytearray([fill]) * (w * h)

    def set(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y * self.w + x] = c

    def get(self, x, y):
        return self.px[y * self.w + x]

    def rect(self, x, y, w, h, c):
        x0, x1 = max(0, x), min(self.w, x + w)
        if x1 <= x0:
            return
        row = bytes([c]) * (x1 - x0)
        for yy in range(max(0, y), min(self.h, y + h)):
            self.px[yy * self.w + x0: yy * self.w + x1] = row

    def frame(self, x, y, w, h, c):
        self.rect(x, y, w, 1, c)
        self.rect(x, y + h - 1, w, 1, c)
        self.rect(x, y, 1, h, c)
        self.rect(x + w - 1, y, 1, h, c)

    def shade(self, x, y, w, h, c=BLACK):
        for yy in range(y, y + h):
            for xx in range(x, x + w):
                if (xx + yy) & 1:
                    self.set(xx, yy, c)

    def disc(self, cx, cy, r, fn):
        for yy in range(cy - r, cy + r + 1):
            for xx in range(cx - r, cx + r + 1):
                if (xx - cx) ** 2 + (yy - cy) ** 2 <= r * r:
                    c = fn(xx, yy)
                    if c is not None:
                        self.set(xx, yy, c)

    def sprite(self, x, y, rows, scale=1):
        for j, row in enumerate(rows):
            for i, ch in enumerate(row):
                if ch != '.':
                    self.rect(x + i * scale, y + j * scale, scale, scale, int(ch, 16))

    def text(self, x, y, s, fg, font, bg=None, scale=1):
        for ch in s:
            code = ch if isinstance(ch, int) else font.code(ch)
            if bg is not None:
                self.rect(x, y, 8 * scale, 8 * scale, bg)
            for j, bits in enumerate(font.glyphs[code]):
                for i in range(8):
                    if bits & (0x80 >> i):
                        self.rect(x + i * scale, y + j * scale, scale, scale, fg)
            x += 8 * scale
        return x

    def save(self, path, scale=1):
        raw = bytearray()
        for y in range(self.h):
            row = self.px[y * self.w:(y + 1) * self.w]
            if scale > 1:
                wide = bytearray(self.w * scale)
                for k in range(scale):
                    wide[k::scale] = row
                row = wide
            raw += (b'\0' + bytes(row)) * scale

        def chunk(tag, body):
            return (struct.pack('>I', len(body)) + tag + body
                    + struct.pack('>I', zlib.crc32(tag + body)))
        with open(path, 'wb') as f:
            f.write(b'\x89PNG\r\n\x1a\n')
            f.write(chunk(b'IHDR', struct.pack('>IIBBBBB', self.w * scale, self.h * scale, 8, 3, 0, 0, 0)))
            f.write(chunk(b'PLTE', b''.join(bytes(c) for c in PAL)))
            f.write(chunk(b'IDAT', zlib.compress(bytes(raw), 9)))
            f.write(chunk(b'IEND', b''))


ICONS = {
    'web': """
.....111111.....
...1199AA9911...
..19AAAA9AAA91..
.199AAAA99AA991.
.19AAAAA999AA91.
1999AAA99999A991
19999AA999999991
199999A99AA99991
199999999AAAA991
1999999AAAAAA991
19999999AAAAA991
.19999999AAAA91.
.199999999AA991.
..199999999991..
...1199999911...
.....111111.....""",
    'files': """
................
................
.66666..........
6EEEEE6.........
6EEEEEE66666666.
6EEEEEEEEEEEEEE6
6E666666666666E6
66EEEEEEEEEEEE66
6EEEEEEEEEEEEEE6
6EEEEEEEEEEEEEE6
6EEEEEEEEEEEEEE6
6EEEEEEEEEEEEEE6
6EEEEEEEEEEEEEE6
6666666666666666
................
................""",
    'terminal': """
8888888888888888
8777777777777778
8700000000000078
8700000000000078
870A000000000078
8700A00000000078
87000A0000000078
8700A00000000078
870A000AAAA00078
8700000000000078
8700000000000078
8777777777777778
8888888888888888
.....888888.....
...8888888888...
................""",
    'editor': """
..111111111.....
..1FFFFFFF11....
..1FFFFFFF1F1...
..1F99999F1111..
..1FFFFFFFFFF1..
..1F99999999F1..
..1FFFFFFFFCC1..
..1F9999999CCC..
..1FFFFFFFECC...
..1F9999FEEE1...
..1FFFFFEEEF1...
..1F99F0EEFF1...
..1FFF00FFFF1...
..1FFFFFFFFF1...
..11111111111...
................""",
    'calc': """
..888888888888..
..877777777778..
..87AAAAAAAA78..
..87AAAAAA0A78..
..87AAAAAAAA78..
..877777777778..
..87FF7FF7CC78..
..87FF7FF7CC78..
..877777777778..
..87FF7FF7CC78..
..87FF7FF7CC78..
..877777777778..
..87FF7FF7EE78..
..87FF7FF7EE78..
..877777777778..
..888888888888..""",
    'snake': """
................
....222222......
...2AAAAAA2.....
..2AA0AA0AA2....
..2AAAAAAAA2....
...2AAAAAA2.....
....22AA22...44.
.....2AA2...4C4.
....2AAA2....4..
..22AAA2........
.2AAAA2...2222..
2AAA22..22AAAA2.
2AA2...2AAAAAA2.
2AAA222AAA22AA2.
.2AAAAAAA2..22..
..2222222.......""",
    'wifi': """
................
.....999999.....
...9999999999...
..9999....9999..
.999........999.
99....9999....99
....99999999....
...9999..9999...
...99......99...
......9999......
.....999999.....
.....99..99.....
.......99.......
......9999......
.......99.......
................""",
    'sound': """
................
.......55....D..
......555..D..D.
.....5555...D..D
..5555555.D..D.D
..5DDD555..D.D.D
..5DDD555..D.D.D
..5DDD555..D.D.D
..5DDD555..D.D.D
..5DDD555..D.D.D
..5555555.D..D.D
.....5555...D..D
......555..D..D.
.......55....D..
................
................""",
    'more': """
................
.CCCCCC..999999.
.CCCCCC..999999.
.CCCCCC..999999.
.CCCCCC..999999.
.CCCCCC..999999.
.CCCCCC..999999.
................
................
.AAAAAA..EEEEEE.
.AAAAAA..EEEEEE.
.AAAAAA..EEEEEE.
.AAAAAA..EEEEEE.
.AAAAAA..EEEEEE.
.AAAAAA..EEEEEE.
................""",
    'power': """
................
.......CC.......
.......CC.......
...CC..CC..CC...
..CC...CC...CC..
.CC....CC....CC.
.CC....CC....CC.
CC.....CC.....CC
CC............CC
CC............CC
.CC..........CC.
.CC..........CC.
..CC........CC..
...CCC....CCC...
....CCCCCCCC....
......CCCC......""",
}
ICONS = {k: v.strip().splitlines() for k, v in ICONS.items()}
