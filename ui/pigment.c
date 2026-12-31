/* Pigment: paint with 16 colours. */
#include "z16.h"
#include <math.h>
#include <unistd.h>

enum { PEN, BRUSH, SPRAY, FILL, LINE, FRAME, BOX, RING, DISC, TXT, PICK, MOVE, NTOOLS };
static const char *const names[] = { "Pencil", "Brush", "Spray", "Fill", "Line", "Frame", "Box", "Ring", "Disc", "Text", "Pick a colour", "Move a piece" };
static const char *const art[NTOOLS][9] = {
    { ".......##", "......#.#", ".....#.#.", "....#.#..", "...#.#...", "..#.#....", ".#.#.....", ".##......", "##......." }, { ".......##", "......###", ".....###.", "....###..", "..####...", ".#####...", ".####....", "####.....", "##......." },
    { "#.#..###.", ".#.#.###.", "#.#.#####", ".#..#####", "#...#####", "....#####", "....#####", "....#####", "....#####" }, { "....#....", "...###...", "..##.##..", ".##...##.", "##########", "#########", ".#######.", "..#####.#", "...###..#" },
    { "#........", ".#.......", "..#......", "...#.....", "....#....", ".....#...", "......#..", ".......#.", "........#" }, { "#########", "#.......#", "#.......#", "#.......#", "#.......#", "#.......#", "#.......#", "#.......#", "#########" },
    { "#########", "#########", "#########", "#########", "#########", "#########", "#########", "#########", "#########" }, { "..#####..", ".#.....#.", "#.......#", "#.......#", "#.......#", "#.......#", "#.......#", ".#.....#.", "..#####.." },
    { "..#####..", ".#######.", "#########", "#########", "#########", "#########", "#########", ".#######.", "..#####.." }, { "..#####..", "....#....", "....#....", "....#....", "....#....", "....#....", "....#....", "....#....", "...###..." },
    { "......##.", ".....####", "...#####.", "....###..", "...#.##..", "..#.#....", ".#.#.....", "#.#......", "##......." }, { "#.#.#.#.#", ".........", "#.......#", ".........", "#.......#", ".........", "#.......#", ".........", "#.#.#.#.#" } };

static int w = 192, h = 120, tool_ = BRUSH, a = 0, b = 15, size = 3, zoom = 2, ox, oy, grid, mix, dirty;
static uint8_t *px, *undo[40];
static int uw[40], uh[40], nu, at;
static char path[1200], note[200];

static void keep(void) {                        /* call before every change */
    while (nu > at) free(undo[--nu]);
    if (nu == 40) { free(undo[0]); memmove(undo, undo + 1, sizeof undo[0] * 39); memmove(uw, uw + 1, sizeof uw[0] * 39); memmove(uh, uh + 1, sizeof uh[0] * 39); nu--; }
    undo[nu] = malloc(w * h);
    memcpy(undo[nu], px, w * h);
    uw[nu] = w;
    uh[nu++] = h;
    at = nu;
    dirty = 1;
}
static void step(int back) {
    if (back ? at == 0 : at + 1 >= nu) return;
    if (back && at == nu) { int k = at; keep(); at = k; }
    at += back ? -1 : 1;
    free(px);
    w = uw[at];
    h = uh[at];
    px = malloc(w * h);
    memcpy(px, undo[at], w * h);
}

static void dot(int x, int y, int c) { if (x >= 0 && y >= 0 && x < w && y < h) { if (mix && ((x + y) & 1)) return; px[y * w + x] = c; } }
static void blob(int x, int y, int c, int s) {
    if (s <= 1) { dot(x, y, c); return; }
    double r = s / 2.0;
    for (int j = -s; j <= s; j++) for (int i = -s; i <= s; i++) if (hypot(i + (s & 1 ? 0 : .5), j + (s & 1 ? 0 : .5)) <= r) dot(x + i, y + j, c);
}
static void stroke(int x0, int y0, int x1, int y1, int c, int s) {
    int n = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0);
    for (int i = 0; i <= n; i++) blob(x0 + (n ? (x1 - x0) * i / (double)n + (x1 > x0 ? .5 : -.5) * (x1 != x0) : 0), y0 + (n ? (y1 - y0) * i / (double)n + (y1 > y0 ? .5 : -.5) * (y1 != y0) : 0), c, s);
}
static void flood(int x, int y, int c) {
    int from = x >= 0 && y >= 0 && x < w && y < h ? px[y * w + x] : -1, n = 0;
    if (from < 0 || (from == c && !mix)) return;
    int *q = malloc(sizeof *q * (w * h + 1));
    uint8_t *seen = calloc(w, h);
    q[n++] = y * w + x;
    seen[q[0]] = 1;
    for (int i = 0; i < n; i++) {
        int k = q[i], u = k % w, v = k / w;
        dot(u, v, c);
        const int d[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int j = 0; j < 4; j++) { int p = u + d[j][0], r = v + d[j][1]; if (p < 0 || r < 0 || p >= w || r >= h || seen[r * w + p] || px[r * w + p] != from) continue; seen[r * w + p] = 1; q[n++] = r * w + p; }
    }
    free(q);
    free(seen);
}
static void shape(int t, int x0, int y0, int x1, int y1, int c, int square) {
    if (square && t != LINE) { int d = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0); x1 = x0 + (x1 < x0 ? -d : d); y1 = y0 + (y1 < y0 ? -d : d); }
    if (square && t == LINE) { if (abs(x1 - x0) > 2 * abs(y1 - y0)) y1 = y0; else if (abs(y1 - y0) > 2 * abs(x1 - x0)) x1 = x0; else y1 = y0 + (y1 < y0 ? -1 : 1) * abs(x1 - x0); }
    if (t == LINE) { stroke(x0, y0, x1, y1, c, size); return; }
    int l = x0 < x1 ? x0 : x1, r = x0 + x1 - l, u = y0 < y1 ? y0 : y1, d = y0 + y1 - u, s = size;
    if (t == FRAME || t == BOX) { for (int y = u; y <= d; y++) for (int x = l; x <= r; x++) if (t == BOX || x < l + s || x > r - s || y < u + s || y > d - s) dot(x, y, c); return; }
    double cx = (l + r) / 2.0, cy = (u + d) / 2.0, rx = (r - l) / 2.0 + .5, ry = (d - u) / 2.0 + .5;
    for (int y = u; y <= d; y++) for (int x = l; x <= r; x++) {
        double q = pow((x - cx) / rx, 2) + pow((y - cy) / ry, 2), in = rx > s && ry > s ? pow((x - cx) / (rx - s), 2) + pow((y - cy) / (ry - s), 2) : 2;
        if (q <= 1 && (t == DISC || in > 1)) dot(x, y, c);
    }
}

static int open_file(const char *p) {
    Pic q;
    if (!pic_load(p, &q)) { ask("Pigment", "pigment", "This picture can't be opened.", "OK", NULL, NULL); return 0; }
    int tw = q.w, th = q.h, how = 0, few = 1;
    for (long i = 0; i < (long)q.w * q.h && few; i++) { uint32_t c = q.px[i]; int ok = 0; for (int k = 0; k < 16; k++) ok |= c == colour_rgb(VGAC(k)); few = ok; }
    if (!few || tw > 1000 || th > 700) {
        double k = fmin(1, fmin(640.0 / tw, 400.0 / th));
        tw = tw * k < 1 ? 1 : tw * k;
        th = th * k < 1 ? 1 : th * k;
        how = few ? 0 : 2;
    }
    keep();
    free(px);
    w = tw;
    h = th;
    px = malloc(w * h);
    pic_dither(&q, w, h, px, how);
    free(q.px);
    snprintf(path, sizeof path, "%s", p);
    if (how) { char *d = strrchr(path, '.'); if (d) strcpy(d, " (16 colours).png"); }
    dirty = how != 0;
    ox = oy = 0;
    zoom = w <= 100 ? 4 : w <= 240 ? 2 : 1;
    return 1;
}
static int save(int as) {
    char p[1200];
    snprintf(p, sizeof p, "%s", path);
    if (as || !p[0]) { if (!p[0]) snprintf(p, sizeof p, "%s/Pictures/", home_dir()); if (!ask_file("Save picture", p, sizeof p, 1, ".png.bmp.jpg")) return 0; }
    Pic q = { w, h, malloc((size_t)w * h * 4) };
    for (int i = 0; i < w * h; i++) q.px[i] = colour_rgb(VGAC(px[i]));
    int ok = pic_save(p, &q);
    free(q.px);
    if (!ok) { ask("Save picture", "pigment", "The picture can't be saved there.", "OK", NULL, NULL); return 0; }
    strcpy(path, p);
    dirty = 0;
    strcpy(note, "Saved.");
    return 1;
}
static int may_leave(void) {
    if (!dirty) return 1;
    int k = ask("Save?", "pigment", "This picture has changes that are not saved yet.", "Save", "Throw away", "Go back");
    return k == 1 || (k == 0 && save(0));
}
static void turn(int how) {                     /* 0 mirror, 1 upside down, 2 quarter turn */
    keep();
    uint8_t *q = malloc(w * h);
    int nw = how == 2 ? h : w, nh = how == 2 ? w : h;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) q[how == 2 ? x * nw + (h - 1 - y) : (how ? h - 1 - y : y) * w + (how ? x : w - 1 - x)] = px[y * w + x];
    free(px);
    px = q;
    w = nw;
    h = nh;
}
static void resize(int nw, int nh, int stretch) {
    keep();
    uint8_t *q = malloc(nw * nh);
    for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++) { int u = stretch ? x * w / nw : x, v = stretch ? y * h / nh : y; q[y * nw + x] = u < w && v < h ? px[v * w + u] : b; }
    free(px);
    px = q;
    w = nw;
    h = nh;
}
static int ask_size(const char *t, int *nw, int *nh) {
    char s[40];
    snprintf(s, sizeof s, "%d x %d", *nw, *nh);
    if (!ask_text(t, "Width x height:", s, sizeof s, 0)) return 0;
    if (sscanf(s, "%d%*[ xX*,]%d", nw, nh) != 2 || *nw < 1 || *nh < 1 || *nw > 1920 || *nh > 1200) { ask(t, "pigment", "Type two numbers, like 320 x 200. The biggest size is 1920 x 1200.", "OK", NULL, NULL); return 0; }
    return 1;
}

int pigment_main(int argc, char **argv) {
    px = malloc(w * h);
    memset(px, 15, w * h);
    Win *v = z_app("pigment", "Pigment", "pigment", 480, 320, 0);
    if (argc > 1) { char p[1200]; if (full_path(argv[1], p, sizeof p)) open_file(p); }
    enum { CX = 48, CY = 18 };
    int down = 0, sx = 0, sy = 0, lx = 0, ly = 0, pan = 0, col = 0;
    int has = 0, mx0 = 0, my0 = 0, mw = 0, mh = 0, fx = 0, fy = 0, lift = 0;    /* the piece being moved */
    uint8_t *piece = NULL, *base = NULL;
    char title[300] = "", t[300];
    Ev e = { .type = EV_TICK };
    for (;;) {
        int W = v->w, H = v->h, act = 0, cw = W - CX - 10, ch = H - CY - 48;
        int over_c = 0;
        zg = v;
        ui = &e;
        int mxl = w * zoom - cw, myl = h * zoom - ch;
        if (e.type == EV_WHEEL && over(CX, CY, cw, ch)) {
            if (CTRL(&e)) { int z = zoom + (e.button > 0 ? 1 : -1) * (zoom >= 4 ? 2 : 1); zoom = z < 1 ? 1 : z > 16 ? 16 : z; } else if (SHIFT(&e)) ox -= e.button * 24; else oy -= e.button * 24;
            mxl = w * zoom - cw;
            myl = h * zoom - ch;
        }
        if (e.type == EV_MOVE && pan) { ox += lx - e.x; oy += ly - e.y; lx = e.x; ly = e.y; }
        ox = ox > mxl ? mxl : ox; oy = oy > myl ? myl : oy;
        ox = ox < 0 ? 0 : ox; oy = oy < 0 ? 0 : oy;
        int px0 = CX + (mxl < 0 ? -mxl / 2 : 0), py0 = CY + (myl < 0 ? -myl / 2 : 0);
        int x = (ui_mx - px0 + ox) / zoom - (ui_mx - px0 + ox < 0), y = (ui_my - py0 + oy) / zoom - (ui_my - py0 + oy < 0);
        over_c = over(CX, CY, cw, ch);
        int inside = over_c && x >= 0 && y >= 0 && x < w && y < h;

        if (e.type == EV_KEY) {
            KeySym k = e.key;
            if (CTRL(&e)) act = k == XK_z ? SHIFT(&e) ? 7 : 6 : k == XK_y ? 7 : k == XK_s ? SHIFT(&e) ? 4 : 3 : k == XK_o ? 2 : k == XK_n ? 1 : k == XK_q || k == XK_w ? 9 : 0;
            else if (k == XK_plus || k == XK_equal) zoom = zoom < 16 ? zoom + (zoom >= 4 ? 2 : 1) : 16;
            else if (k == XK_minus) zoom = zoom > 1 ? zoom - (zoom > 4 ? 2 : 1) : 1;
            else if (k == XK_bracketleft && size > 1) size--;
            else if (k == XK_bracketright && size < 40) size++;
            else if (k == XK_x) { int q = a; a = b; b = q; }
            else if (k == XK_g) grid = !grid;
            else if (k == XK_Escape || k == XK_Return) has = 0;
            else if (k == XK_Delete && has) { memcpy(px, base, w * h); has = 0; }
            else { static const char hot[] = "pbsflrecdtim"; const char *q = e.ch ? strchr(hot, e.ch | 32) : NULL; if (q) { tool_ = q - hot; has = 0; } }
        }
        if (e.type == EV_DOWN && over_c && !act) {
            note[0] = 0;
            if (e.button == 2) { pan = 1; lx = e.x; ly = e.y; }
            else if (tool_ == PICK || ALT(&e)) { if (inside) { if (e.button == 1) a = px[y * w + x]; else b = px[y * w + x]; } }
            else if (tool_ == TXT) {
                char s[200] = "";
                if (inside && ask_text("Text", "What to write:", s, sizeof s, 0) && s[0]) {
                    keep();
                    int k = size < 2 ? 1 : (size + 2) / 3, l = ulen(s);
                    Win tmp = { .w = l * 8 * k, .h = 8 * k, .px = calloc(l * 8 * k, 8 * k) };
                    zg = &tmp;
                    bigtext(0, 0, s, 1, k);
                    for (int j = 0; j < tmp.h; j++) for (int i = 0; i < tmp.w; i++) if (tmp.px[j * tmp.w + i]) dot(x + i, y + j, e.button == 1 ? a : b);
                    free(tmp.px);
                    zg = v;
                }
                e.type = EV_TICK;
                continue;
            } else if (tool_ == MOVE && has && x >= mx0 && y >= my0 && x < mx0 + mw && y < my0 + mh) { down = 3; fx = x - mx0; fy = y - my0; }
            else {
                col = e.button == 1 ? a : b;
                has = 0;
                down = 1;
                sx = lx = x;
                sy = ly = y;
                if (tool_ != MOVE) keep();
                if (tool_ == FILL) { flood(x, y, col); down = 0; }
                if (tool_ == PEN) dot(x, y, col);
                if (tool_ == BRUSH) blob(x, y, col, size);
            }
        }
        if (down == 1 && (e.type == EV_MOVE || (tool_ == SPRAY && e.type == EV_TICK))) {
            if (tool_ == PEN || tool_ == BRUSH) stroke(lx, ly, x, y, col, tool_ == PEN ? 1 : size);
            if (tool_ == SPRAY) for (int i = 0; i < size * 3 + 4; i++) { double r = sqrt(rand() / (double)RAND_MAX) * (size * 2 + 3), q = rand() * 6.283 / RAND_MAX; dot(x + cos(q) * r, y + sin(q) * r, col); }
            lx = x;
            ly = y;
        }
        if (down == 3 && e.type == EV_MOVE) {
            if (!lift) { keep(); lift = 1; }
            mx0 = x - fx;
            my0 = y - fy;
            memcpy(px, base, w * h);
            for (int j = 0; j < mh; j++) for (int i = 0; i < mw; i++) { int u = mx0 + i, q = my0 + j; if (u >= 0 && q >= 0 && u < w && q < h) px[q * w + u] = piece[j * mw + i]; }
        }
        if (e.type == EV_UP) {
            if (down == 1 && tool_ >= LINE && tool_ <= DISC) shape(tool_, sx, sy, x, y, col, SHIFT(&e));
            if (down == 1 && tool_ == MOVE) {
                int l = sx < x ? sx : x, r = sx + x - l, u = sy < y ? sy : y, d = sy + y - u;
                l = l < 0 ? 0 : l; u = u < 0 ? 0 : u; r = r >= w ? w - 1 : r; d = d >= h ? h - 1 : d;
                if (r - l > 1 && d - u > 1) {
                    has = 1; lift = 0; mx0 = l; my0 = u; mw = r - l + 1; mh = d - u + 1;
                    free(piece); free(base);
                    piece = malloc(mw * mh);
                    base = malloc(w * h);
                    memcpy(base, px, w * h);
                    for (int j = 0; j < mh; j++) for (int i = 0; i < mw; i++) { piece[j * mw + i] = px[(u + j) * w + l + i]; base[(u + j) * w + l + i] = b; }
                }
            }
            down = pan = 0;
        }

        /* the picture */
        rect(0, 0, W, H, WHITE);
        for (int j = CY; j < CY + ch; j++) for (int i = CX; i < CX + cw; i++) pset(i, j, (i + j) & 1 ? LGRAY : DGRAY);
        uint8_t *shown = px, *tmp = NULL;
        if (down == 1 && tool_ >= LINE && tool_ <= DISC) { tmp = px; px = malloc(w * h); memcpy(px, tmp, w * h); shape(tool_, sx, sy, x, y, col, e.type != EV_TICK && SHIFT(&e)); shown = px; }
        for (int j = py0 < CY ? CY : py0; j < CY + ch; j++) {
            int q = (j - py0 + oy) / zoom;
            if (q >= h) break;
            for (int i = px0 < CX ? CX : px0; i < CX + cw; i++) { int u = (i - px0 + ox) / zoom; if (u >= w) break; v->px[j * W + i] = VGAC(shown[q * w + u]); }
        }
        if (tmp) { free(px); px = tmp; }
        if (grid && zoom >= 4) for (int j = CY; j < CY + ch; j++) for (int i = CX; i < CX + cw; i++) { int u = i - px0 + ox, q = j - py0 + oy; if (u >= 0 && q >= 0 && u < w * zoom && q < h * zoom && ((u % zoom == 0 && (q & 1)) || (q % zoom == 0 && (u & 1)))) pset(i, j, DGRAY); }
        if (has || (down == 1 && tool_ == MOVE)) {
            int l = has ? mx0 : sx < x ? sx : x, u = has ? my0 : sy < y ? sy : y, q = has ? mw : abs(x - sx) + 1, r = has ? mh : abs(y - sy) + 1, X = px0 - ox + l * zoom, Y = py0 - oy + u * zoom, ant = z_ms() / 150;
            for (int i = 0; i < q * zoom; i++) { int c = (i + ant) & 4 ? VGAC(0) : VGAC(15); if (X + i >= CX) { pset(X + i, Y, c); pset(X + i, Y + r * zoom - 1, c); } }
            for (int i = 0; i < r * zoom; i++) { int c = (i + ant) & 4 ? VGAC(0) : VGAC(15); if (Y + i >= CY) { pset(X, Y + i, c); pset(X + q * zoom - 1, Y + i, c); } }
        }
        if (inside && !down && (tool_ == BRUSH || tool_ == PEN) && zoom * size > 3) { int s = tool_ == PEN ? 1 : size; frame(px0 - ox + (x - s / 2) * zoom, py0 - oy + (y - s / 2) * zoom, s * zoom, s * zoom, VGAC(px[y * w + x] < 8 ? 15 : 0)); }
        rect(0, 0, W, CY, WHITE);
        rect(0, CY + ch, W, H - CY - ch, WHITE);
        frame(CX - 1, CY - 1, cw + 2, ch + 2, BLUE);
        vscroll(W - 9, CY, ch, h * zoom, ch, &oy);
        if (mxl > 0) { int k = cw * cw / (w * zoom); shade(CX, CY + ch + 2, cw, 4, LGRAY); rect(CX + (cw - k) * ox / mxl, CY + ch + 2, k, 4, BLUE); if (hit(CX, CY + ch + 1, cw, 6)) ox = (e.x - CX - k / 2) * mxl / (cw - k > 0 ? cw - k : 1); }
        /* tools */
        int bx = 4;
        if (tool(&bx, 2, "New", PURPLE)) act = 1;
        if (tool(&bx, 2, "Open", BLUE)) act = 2;
        if (tool(&bx, 2, "Save", GREEN)) act = 3;
        if (tool(&bx, 2, "Undo", at ? BLUE : LGRAY)) act = 6;
        if (tool(&bx, 2, "Redo", at + 1 < nu ? BLUE : LGRAY)) act = 7;
        if (tool(&bx, 2, "Picture ▼", CYAN)) act = 8;
        if (tool(&bx, 2, "-", DGRAY)) zoom = zoom > 1 ? zoom - (zoom > 4 ? 2 : 1) : 1;
        if (tool(&bx, 2, "+", DGRAY)) zoom = zoom < 16 ? zoom + (zoom >= 4 ? 2 : 1) : 16;
        int tip = -1;
        for (int i = 0; i < NTOOLS; i++) {
            int X = 4 + i % 2 * 20, Y = CY + i / 2 * 20, o = over(X, Y, 18, 18), on = i == tool_;
            rect(X, Y, 18, 18, on || o ? HBG : WHITE);
            frame(X, Y, 18, 18, on ? RED : BLUE);
            for (int j = 0; j < 9; j++) for (int q = 0; q < 9; q++) if (art[i][j][q] == '#') pset(X + 5 + q, Y + 5 + j, on || o ? HFG : BLUE);
            if (o) tip = i;
            if (hit(X, Y, 18, 18)) { tool_ = i; has = 0; }
        }
        int Y = CY + 124;
        rect(14, Y + 8, 26, 18, VGAC(b)); frame(14, Y + 8, 26, 18, BLUE);
        rect(4, Y, 26, 18, VGAC(a)); frame(4, Y, 26, 18, BLUE);
        if (hit(4, Y, 38, 28)) { int q = a; a = b; b = q; }
        Y += 32;
        for (int i = 0; i < 4; i++) { static const int s[] = { 1, 3, 6, 12 }; int X = 4 + i % 2 * 20, y2 = Y + i / 2 * 20, o = over(X, y2, 18, 18), on = size == s[i]; rect(X, y2, 18, 18, on || o ? HBG : WHITE); frame(X, y2, 18, 18, on ? RED : BLUE); int r = i * 2 + 1 + (i == 3) * 3; rect(X + 9 - r / 2, y2 + 9 - r / 2, r, r, on || o ? HFG : BLUE); if (hit(X, y2, 18, 18)) size = s[i]; }
        if (check(4, Y + 46, "50%", mix)) mix = !mix;
        for (int i = 0; i < 16; i++) {
            int cw2 = (W - CX - 8) / 16, X = CX + i * cw2, y2 = CY + ch + 10;
            rect(X, y2, cw2 - 2, 16, VGAC(i));
            frame(X, y2, cw2 - 2, 16, i == a ? RED : BLUE);
            if (i == a) frame(X + 1, y2 + 1, cw2 - 4, 14, RED);
            if (hit(X, y2, cw2 - 2, 16)) a = i;
            if (hit2(X, y2, cw2 - 2, 16)) b = i;
        }
        rect(0, H - 13, W, 13, BLUE);
        if (tip >= 0) text(6, H - 10, names[tip], WHITE, CLEAR);
        else if (inside) textf(6, H - 10, WHITE, "%d, %d", x, y);
        else text(6, H - 10, note, WHITE, CLEAR);
        snprintf(t, sizeof t, "%s   size %d   %d x %d   zoom %d", names[tool_], size, w, h, zoom);
        text_right(W - 6, H - 10, t, WHITE);
        z_present(v);
        const char *bn = strrchr(path, '/');
        snprintf(t, sizeof t, "Pigment  %.200s%s", path[0] ? bn ? bn + 1 : path : "new picture", dirty ? " *" : "");
        if (strcmp(t, title)) { z_title(v, t); strcpy(title, t); }

        if (e.type == EV_CLOSE) act = 9;
        if (act == 1 && may_leave()) { int nw = 192, nh = 120; if (ask_size("New picture", &nw, &nh)) { nu = at = 0; free(px); w = nw; h = nh; px = malloc(w * h); memset(px, b, w * h); path[0] = 0; dirty = has = 0; zoom = w <= 100 ? 4 : w <= 240 ? 2 : 1; } }
        if (act == 2 && may_leave()) { char p[1200]; snprintf(p, sizeof p, "%s/Pictures", home_dir()); if (ask_file("Open picture", p, sizeof p, 0, PICTURES)) { open_file(p); has = 0; } }
        if (act == 3 || act == 4) save(act == 4);
        if (act == 6 || act == 7) { step(act == 6); has = 0; }
        if (act == 8) {
            static const Item m[] = { { .label = "Save as ...", .key = "Ctrl+Shift+S" }, { .label = "-" }, { .label = "Mirror" }, { .label = "Upside down" }, { .label = "Quarter turn" }, { .label = "-" }, { .label = "Bigger or smaller paper" }, { .label = "Stretch" }, { .label = "-" }, { .label = "Grid", .key = "G" }, { .label = "Wipe clean" }, { .label = "Use as wallpaper" }, { NULL } };
            int k = popup_here(m), nw = w, nh = h;
            if (k == 0) save(1);
            if (k >= 2 && k <= 4) turn(k - 2);
            if ((k == 6 || k == 7) && ask_size(k == 6 ? "Paper size" : "Stretch", &nw, &nh)) resize(nw, nh, k == 7);
            if (k == 9) grid = !grid;
            if (k == 10) { keep(); memset(px, b, w * h); }
            if (k == 11 && save(0)) { char q[1220]; snprintf(q, sizeof q, "%s%s", w * 3 < zlw ? "tile:" : "", path); conf_set("wallpaper", q); settings_changed(); }
            has = 0;
        }
        if (act == 9 && may_leave()) return 0;
        if (act || e.type == EV_KEY || e.type == EV_DOWN) { e.type = EV_TICK; continue; }
        ui = NULL;
        z_next(down == 1 && tool_ == SPRAY ? 25 : has ? 150 : 1000, &e);
    }
}
