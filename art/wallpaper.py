"""The desktop background: a stepped temple at sunset, in 16 colours."""
import math
import random

from pixelkit import *

SKY = [(0.0, BLACK), (0.22, BLUE), (0.50, PURPLE), (0.74, LRED), (0.93, YELLOW), (1.0, WHITE)]


def palm(cv, x, base, height, lean):
    for i in range(height):
        t = i / height
        cx = x + int(lean * t * t)
        cv.rect(cx - 1, base - i, 3 if t < 0.5 else 2, 1, BLACK)
    tx, ty = x + lean, base - height
    for ang in (-160, -135, -100, -70, -40, -15, 10, 170):
        a = math.radians(ang)
        for d in range(int(height * 0.55)):
            px = tx + math.cos(a) * d
            py = ty + math.sin(a) * d + (d * d) / (height * 0.95)
            cv.rect(int(px), int(py), 2, 2, BLACK)


def temple(cv, cx, base, tiers=6, tier_h=24, half=190, shrink=28):
    for i in range(tiers):
        hw = half - i * shrink
        top = base - (i + 1) * tier_h
        for y in range(top, top + tier_h):
            for x in range(cx - hw, cx + hw):
                side = (x - (cx - hw)) / (2 * hw)
                ry, rx = (y - top) // 6, (x + 7 * (((y - top) // 6) & 1))
                if (y - top) % 6 == 5 or rx % 14 == 0:
                    c = dither(x, y, BROWN, BLACK, 0.45 + side * 0.5)
                elif ((x - cx) // 20) & 1:
                    c = dither(x, y, YELLOW, BROWN, 0.55 + side * 0.7)
                else:
                    c = dither(x, y, YELLOW, BROWN, 0.30 + side * 0.8)
                cv.set(x, y, c)
        cv.rect(cx - hw - 2, top, 2 * hw + 4, 2, YELLOW)
        cv.rect(cx - hw - 2, top + 2, 2 * hw + 4, 1, BLACK)
    top = base - tiers * tier_h
    # shrine on the top step
    for y in range(top - 26, top):
        for x in range(cx - 26, cx + 26):
            cv.set(x, y, dither(x, y, YELLOW, BROWN, 0.35 + (x - cx + 26) / 90))
    cv.rect(cx - 30, top - 30, 60, 4, YELLOW)
    cv.rect(cx - 30, top - 26, 60, 1, BLACK)
    # stairs
    for y in range(top, base):
        w = 11 + (y - top) // 14
        cv.rect(cx - w - 4, y, 4, 1, YELLOW)
        cv.rect(cx + w, y, 4, 1, BROWN)
        cv.rect(cx - w, y, 2 * w, 1, (WHITE, LGRAY, DGRAY)[(y - top) % 3])
    # glowing doorway
    cv.rect(cx - 9, top - 20, 18, 20, BLACK)
    for y in range(top - 18, top):
        for x in range(cx - 7, cx + 7):
            cv.set(x, y, dither(x, y, LCYAN, WHITE, 1 - abs(x - cx) / 8))


def draw(w=960, h=540, cx=None, base=None, scale=1.0, seed=7):
    cv = Canvas(w, h)
    rnd = random.Random(seed)
    cx = w // 2 if cx is None else cx
    base = int(h * 0.93) if base is None else base
    horizon = base - 28
    for y in range(h):
        t = min(1.0, y / horizon)
        for x in range(w):
            cv.px[y * w + x] = gradient(x, y, SKY, t)
    for _ in range(w * h // 2600):
        x, y = rnd.randrange(w), int(rnd.random() ** 1.6 * horizon * 0.55)
        c = rnd.choice((WHITE, WHITE, LCYAN, YELLOW))
        cv.set(x, y, c)
        if rnd.random() < 0.12:
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                cv.set(x + dx, y + dy, c)
    # sun behind the temple
    r = int(118 * scale)
    sy = base - int(120 * scale)
    cv.disc(cx, sy, r, lambda x, y: dither(x, y, YELLOW, WHITE, max(0, 1 - math.hypot(x - cx, y - sy) / r)))
    # dunes and ground
    for x in range(w):
        d1 = horizon - int(16 + 11 * math.sin(x / 71) + 6 * math.sin(x / 29 + 1))
        d2 = horizon + int(6 * math.sin(x / 97 + 2) + 3 * math.sin(x / 41))
        for y in range(d1, h):
            if y < d2:
                cv.set(x, y, dither(x, y, LRED, RED, (y - d1) / 26 + 0.25))
            else:
                cv.set(x, y, dither(x, y, BROWN, BLACK, (y - d2) / (h - d2 + 1) * 0.95))
    temple(cv, cx, base, tier_h=int(24 * scale), half=int(190 * scale), shrink=int(28 * scale))
    for y in range(base, h):
        half = 18 + int((y - base) * 2.2)
        for x in range(cx - half, cx + half):
            cv.set(x, y, dither(x, y, LGRAY, BROWN, (y - base) / (h - base + 1) * 0.8))
    palm(cv, cx - int(222 * scale), base + 10, int(74 * scale), -12)
    palm(cv, cx - int(204 * scale), base + 16, int(52 * scale), 10)
    palm(cv, cx + int(214 * scale), base + 12, int(66 * scale), 13)
    return cv


if __name__ == '__main__':
    import sys
    draw().save(sys.argv[1] if len(sys.argv) > 1 else 'wallpaper.png', 2)
