"""Makes a real font file (TTF) of the Uruk letters, for terminals, window titles and Firefox."""
import os
import sys

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, '..', 'art'))
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
import uruk

U = 128                                         # units in one pixel; a letter is 8 pixels wide and high
bits = {32: [0] * 8, 160: [0] * 8, **uruk.glyphs(), **{ord(c): list(bytes.fromhex(h)) for c, h in uruk.HEBREW.items()}}
names = {c: 'u%04X' % c for c in bits}


def outline(rows):
    pen = TTGlyphPen(None)
    for y, r in enumerate(rows):
        x = 0
        while x < 8:                            # every run of pixels in a row is one box
            if r & 0x80 >> x:
                e = x
                while e < 8 and r & 0x80 >> e:
                    e += 1
                t, b = (7 - y) * U, (6 - y) * U
                pen.moveTo((x * U, b)); pen.lineTo((x * U, t)); pen.lineTo((e * U, t)); pen.lineTo((e * U, b)); pen.closePath()
                x = e
            x += 1
    return pen.glyph()


fb = FontBuilder(8 * U, isTTF=True)
order = ['.notdef'] + [names[c] for c in sorted(bits)]
fb.setupGlyphOrder(order)
fb.setupCharacterMap({c: names[c] for c in bits})
g = {names[c]: outline(b) for c, b in bits.items()}
g['.notdef'] = outline([0x7E, 0x42, 0x42, 0x42, 0x42, 0x42, 0x7E, 0])
fb.setupGlyf(g)
fb.setupHorizontalMetrics({n: (8 * U, 0) for n in order})
fb.setupHorizontalHeader(ascent=7 * U, descent=-U)
fb.setupNameTable({'familyName': 'Uruk', 'styleName': 'Regular', 'uniqueFontIdentifier': 'Uruk 2.0', 'fullName': 'Uruk', 'version': 'Version 2.0', 'psName': 'Uruk-Regular',
                   'description': 'The letters of ZigguratOS'})
fb.setupOS2(sTypoAscender=7 * U, sTypoDescender=-U, sTypoLineGap=0, usWinAscent=7 * U, usWinDescent=U, sxHeight=5 * U, sCapHeight=7 * U)
fb.setupPost(isFixedPitch=1)
os.makedirs(os.path.dirname(sys.argv[1]), exist_ok=True)
fb.save(sys.argv[1])
