"""Can the levels of an Ur Maker game be finished? Plays them with the rules of ur/engine.zs, trying every move.
   python3 tests/ur-levels.py game.ur"""
import math
import sys
from collections import deque


def levels(path):
    out, cur = [], None
    for line in open(path).read().split('\n'):
        if line.startswith('level'):
            cur = []
            out.append(cur)
        elif line.startswith('sprite'):
            cur = None
        elif cur is not None and line and len(cur) < 11:
            cur.append(line)
    return out


def solve(m, speed=1.5):
    h, w = len(m), len(m[0])
    sx, sy = next((r.index('@') * 16, j * 16) for j, r in enumerate(m) if '@' in r)

    def tile(px, py, k, o):
        i, j = math.floor(px / 16), math.floor(py / 16)
        if i < 0 or i >= w:
            return '#'
        if j < 0 or j >= h:
            return '.'
        c = m[j][i]
        return '.' if c in '@e' or (c == 'k' and k) or (c == 'L' and o) else c

    def free(x, y, k, o):
        return not any(tile(x + a, y + b, k, o) in '#L' for a in (3, 12) for b in (2, 9, 15))

    q, seen, best = deque([((sx, sy, 0.0, False, False, False), 0)]), set(), 0
    while q:
        (x, y, vy, gr, k, o), n = q.popleft()
        for d in (1, 0, -1):
            for jump in (0, 1):
                x2, v, g, k2, o2 = x, vy, False, k, o
                if d:
                    x2 = x + d * speed if free(x + d * speed, y, k, o) else round(x)
                if jump and gr:
                    v = -6
                if not jump and v < -2:
                    v = -2
                v = min(v + .32, 5)
                ny = y + v
                if v > 0:
                    row = math.floor((ny + 15.9) / 16)
                    foot = row * 16 - 16
                    for s in (3, 12):
                        t = tile(x2 + s, row * 16 + 1, k, o)
                        if y <= foot + .1 and ny >= foot and t in '#L=s':
                            ny, v, g = foot, 0, True
                            if t == 's':
                                v, g = -8.4, False
                                break
                elif not free(x2, ny, k, o):
                    ny, v = math.ceil(ny / 16) * 16 - 2, 0
                    if not free(x2, ny, k, o):
                        ny = y
                if ny > h * 16:
                    continue
                if k and not o:
                    o2 = any(tile(x2 + a, ny + b, k, o) == 'L' for a, b in ((-1, 8), (16, 8), (8, -1), (8, 16)))
                here = [tile(x2 + a, ny + b, k2, o2) for a, b in ((8, 8), (4, 14), (11, 14), (4, 3), (11, 3))]
                if '^' in here:
                    continue
                if 'D' in here:
                    return n, k2 or 'k' in here, o2
                k2 = k2 or 'k' in here
                best = max(best, x2)
                key = (round(x2 / 1.5), round(ny / 3), round(v * 3), g, k2, o2)
                if key not in seen:
                    seen.add(key)
                    q.append(((x2, ny, v, g, k2, o2), n + 1))
    return None, best / 16, len(seen)


bad = 0
for i, m in enumerate(levels(sys.argv[1])):
    r = solve(m)
    print('level %d: %s' % (i + 1, 'can be finished in %.0f seconds%s' % (r[0] / 60, ' with the key' if r[2] else '') if r[0] else 'CAN NOT be finished, stuck at column %.0f' % r[1]))
    bad += r[0] is None
sys.exit(bad)
