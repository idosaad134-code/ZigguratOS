/* Pictures: loading, saving, turning any photo into 16 colours, and the desktop backgrounds. */
#include "z16.h"
#include <math.h>
#include <Imlib2.h>

int pic_load(const char *path, Pic *p) {
    Imlib_Image i = imlib_load_image_immediately_without_cache(path);
    if (!i) return 0;
    imlib_context_set_image(i);
    p->w = imlib_image_get_width();
    p->h = imlib_image_get_height();
    int alpha = imlib_image_has_alpha();
    const uint32_t *s = imlib_image_get_data_for_reading_only();
    p->px = s ? malloc((size_t)p->w * p->h * 4) : NULL;
    for (size_t k = 0; p->px && k < (size_t)p->w * p->h; k++) {
        uint32_t c = s[k], a = alpha ? c >> 24 : 255, o = 0;
        for (int b = 0; b < 24; b += 8) o |= (((c >> b & 255) * a + 255 * (255 - a)) / 255) << b;      /* on white */
        p->px[k] = o;
    }
    imlib_free_image_and_decache();
    return p->px != NULL;
}

int pic_save(const char *path, const Pic *p) {
    Imlib_Image i = imlib_create_image(p->w, p->h);
    if (!i) return 0;
    imlib_context_set_image(i);
    uint32_t *d = imlib_image_get_data();
    for (size_t k = 0; k < (size_t)p->w * p->h; k++) d[k] = p->px[k] | 0xFF000000u;
    imlib_image_put_back_data(d);
    const char *dot = strrchr(path, '.');
    imlib_image_set_format(!dot ? "png" : !strcasecmp(dot, ".jpg") || !strcasecmp(dot, ".jpeg") ? "jpeg" : !strcasecmp(dot, ".bmp") ? "bmp" : "png");
    imlib_save_image(path);
    int bad = imlib_get_error();
    imlib_free_image();
    return !bad;
}

/* The 16 VGA colours, measured with weights close to how eyes see difference. */
static const int V[16][3] = { { 0, 0, 0 }, { 0, 0, 170 }, { 0, 170, 0 }, { 0, 170, 170 }, { 170, 0, 0 }, { 170, 0, 170 }, { 170, 85, 0 }, { 170, 170, 170 },
    { 85, 85, 85 }, { 85, 85, 255 }, { 85, 255, 85 }, { 85, 255, 255 }, { 255, 85, 85 }, { 255, 85, 255 }, { 255, 255, 85 }, { 255, 255, 255 } };

static int nearest(int r, int g, int b) {
    int best = 0, bd = 1 << 30;
    for (int i = 0; i < 16; i++) {
        int dr = r - V[i][0], dg = g - V[i][1], db = b - V[i][2], d = 3 * dr * dr + 5 * dg * dg + 2 * db * db;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

void pic_dither(const Pic *in, int w, int h, uint8_t *out, int how) {
    static const uint8_t m[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    float *er = calloc((size_t)(w + 2) * 6, sizeof *er);
    for (int y = 0; y < h; y++) {
        float *now = er + (y & 1) * (w + 2) * 3 + 3, *nxt = er + (~y & 1) * (w + 2) * 3 + 3;
        memset(nxt - 3, 0, sizeof *nxt * (w + 2) * 3);
        int y0 = (long)y * in->h / h, y1 = (long)(y + 1) * in->h / h;
        if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < w; x++) {
            int x0 = (long)x * in->w / w, x1 = (long)(x + 1) * in->w / w;
            if (x1 <= x0) x1 = x0 + 1;
            int sy = (y1 - y0 + 5) / 6, sx = (x1 - x0 + 5) / 6;     /* up to 6x6 samples are plenty */
            unsigned r = 0, g = 0, b = 0, n = 0;
            for (int v = y0; v < y1; v += sy) for (int u = x0; u < x1; u += sx) { uint32_t c = in->px[(size_t)v * in->w + u]; r += c >> 16 & 255; g += c >> 8 & 255; b += c & 255; n++; }
            float f[3] = { (float)r / n, (float)g / n, (float)b / n };
            if (how == 2) for (int k = 0; k < 3; k++) { f[k] += now[x * 3 + k]; f[k] = f[k] < -40 ? -40 : f[k] > 295 ? 295 : f[k]; }
            else if (how == 1) for (int k = 0; k < 3; k++) f[k] += (m[y & 3][x & 3] - 7.5f) * 6.5f;
            int c = nearest(f[0], f[1], f[2]);
            out[(size_t)y * w + x] = c;
            if (how == 2) for (int k = 0; k < 3; k++) {
                float d = (f[k] - V[c][k]) * .92f;
                now[(x + 1) * 3 + k] += d * 7 / 16;
                nxt[(x - 1) * 3 + k] += d * 3 / 16;
                nxt[x * 3 + k] += d * 5 / 16;
                nxt[(x + 1) * 3 + k] += d / 16;
            }
        }
    }
    free(er);
}

/* ------------------------------------------------------------- backgrounds */
const char *const wall_names[][2] = { { "temple", "Temple at sunset" }, { "night", "Night over Ur" }, { "gate", "Ishtar Gate" }, { "stars", "Stars" },
    { "garden", "Hanging gardens" }, { "bricks", "Lapis bricks" }, { "tablet", "Clay tablet" }, { "waves", "Two rivers" }, { "plain", "Plain" }, { NULL, NULL } };

static uint8_t *B;
static int W, H;
static unsigned seed;
#define RND() ((rand_r(&seed) % 10000) / 10000.0)
static void P(int x, int y, int c) { if (x >= 0 && y >= 0 && x < W && y < H) B[y * W + x] = PIC(c); }
static void R(int x, int y, int w, int h, int c) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) P(x + i, y + j, c); }

typedef struct { double p; int c; } Stop;
static int ramp(int x, int y, const Stop *g, int n, double t) {
    for (int i = 0; i < n - 1; i++)
        if (t <= g[i + 1].p) return dither(x, y, g[i].c, g[i + 1].c, (t - g[i].p) / (g[i + 1].p - g[i].p));
    return g[n - 1].c;
}

static void stars(int n, int bottom, double thick) {
    static const int star[] = { WHITE, WHITE, LCYAN, YELLOW, LGRAY };
    for (int i = 0; i < n; i++) {
        int x = RND() * W, y = pow(RND(), thick) * bottom, c = star[rand_r(&seed) % 5];
        P(x, y, c);
        if (RND() < .12) { P(x + 1, y, c); P(x - 1, y, c); P(x, y + 1, c); P(x, y - 1, c); }
    }
}

static void palm(int x, int base, int height, int lean) {
    for (int i = 0; i < height; i++) { double t = (double)i / height; R(x + (int)(lean * t * t) - 1, base - i, t < .5 ? 3 : 2, 1, BLACK); }
    static const int ang[] = { -160, -135, -100, -70, -40, -15, 10, 170 };
    for (int k = 0; k < 8; k++)
        for (int d = 0; d < height * .55; d++) { double a = ang[k] * M_PI / 180; R(x + lean + cos(a) * d, base - height + sin(a) * d + d * d / (height * .95), 2, 2, BLACK); }
}

static void temple(int cx, int base, int dark) {
    enum { TIERS = 6, TH = 24, HALF = 190, SHRINK = 28 };
    int hi = dark ? BROWN : YELLOW, lo = dark ? BLACK : BROWN;
    for (int i = 0; i < TIERS; i++) {
        int hw = HALF - i * SHRINK, top = base - (i + 1) * TH;
        for (int y = top; y < top + TH; y++)
            for (int x = cx - hw; x < cx + hw; x++) {
                double side = (x - (cx - hw)) / (2.0 * hw);
                int row = (y - top) / 6, brick = x + 7 * (row & 1), c;
                if ((y - top) % 6 == 5 || brick % 14 == 0) c = dither(x, y, lo, BLACK, .45 + side * .5);
                else c = dither(x, y, hi, lo, (((x - cx + 2000) / 20) & 1 ? .55 : .3) + side * .75);
                P(x, y, c);
            }
        R(cx - hw - 2, top, 2 * hw + 4, 2, hi);
        R(cx - hw - 2, top + 2, 2 * hw + 4, 1, BLACK);
    }
    int top = base - TIERS * TH;
    for (int y = top - 26; y < top; y++) for (int x = cx - 26; x < cx + 26; x++) P(x, y, dither(x, y, hi, lo, .35 + (x - cx + 26) / 90.0));
    R(cx - 30, top - 30, 60, 4, hi);
    R(cx - 30, top - 26, 60, 1, BLACK);
    for (int y = top; y < base; y++) {
        static const int step[] = { WHITE, LGRAY, DGRAY }, nstep[] = { LGRAY, DGRAY, BLACK };
        int w = 11 + (y - top) / 14;
        R(cx - w - 4, y, 4, 1, hi);
        R(cx + w, y, 4, 1, lo);
        R(cx - w, y, 2 * w, 1, (dark ? nstep : step)[(y - top) % 3]);
    }
    R(cx - 9, top - 20, 18, 20, BLACK);
    for (int y = top - 18; y < top; y++) for (int x = cx - 7; x < cx + 7; x++) P(x, y, dither(x, y, dark ? YELLOW : LCYAN, WHITE, 1 - abs(x - cx) / 8.0));
}

static void scene(int night) {
    static const Stop day[] = { { 0, BLACK }, { .22, BLUE }, { .5, PURPLE }, { .74, LRED }, { .93, YELLOW }, { 1, WHITE } };
    static const Stop dark[] = { { 0, BLACK }, { .5, BLACK }, { .8, BLUE }, { 1, LBLUE } };
    int cx = W / 2, base = H - 32, horizon = base - 28;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) P(x, y, night ? ramp(x, y, dark, 4, (double)y / horizon) : ramp(x, y, day, 6, y < horizon ? (double)y / horizon : 1));
    stars(W * H / (night ? 900 : 2600), horizon * (night ? .9 : .55), night ? 1.2 : 1.6);
    int r = night ? 34 : 118, sx = night ? cx + W / 4 : cx, sy = night ? H / 5 : base - 120;
    for (int y = sy - r; y <= sy + r; y++)
        for (int x = sx - r; x <= sx + r; x++) {
            double d = hypot(x - sx, y - sy);
            if (d > r) continue;
            if (night) { if (hypot(x - sx + 16, y - sy - 6) > r - 2) P(x, y, dither(x, y, WHITE, YELLOW, d / r * .5)); }
            else P(x, y, dither(x, y, YELLOW, WHITE, 1 - d / r));
        }
    for (int x = 0; x < W; x++) {
        int d1 = horizon - (int)(16 + 11 * sin(x / 71.0) + 6 * sin(x / 29.0 + 1)), d2 = horizon + (int)(6 * sin(x / 97.0 + 2) + 3 * sin(x / 41.0));
        for (int y = d1; y < H; y++)
            if (night) P(x, y, y < d2 ? dither(x, y, BLUE, BLACK, (y - d1) / 30.0 + .3) : dither(x, y, DGRAY, BLACK, .55 + (double)(y - d2) / (H - d2 + 1) * .45));
            else P(x, y, y < d2 ? dither(x, y, LRED, RED, (y - d1) / 26.0 + .25) : dither(x, y, BROWN, BLACK, (double)(y - d2) / (H - d2 + 1) * .95));
    }
    temple(cx, base, night);
    for (int y = base; y < H; y++) {
        int half = 18 + (y - base) * 2.2;
        for (int x = cx - half; x < cx + half; x++) P(x, y, dither(x, y, night ? DGRAY : LGRAY, night ? BLACK : BROWN, (double)(y - base) / (H - base + 1) * .8));
    }
    palm(cx - 222, base + 10, 74, -12);
    palm(cx - 204, base + 16, 52, 10);
    palm(cx + 214, base + 12, 66, 13);
    if (night) for (int k = 0; k < 5; k++) {        /* camp fires */
        int fx = W * (k * 2 + 1) / 10 + (int)(RND() * 40), fy = base + 6 + (int)(RND() * 16);
        for (int y = -14; y < 15; y++) for (int x = -14; x < 15; x++) { double d = hypot(x, y * 1.4) / 14; if (d < 1 && dither(fx + x, fy + y, 0, 1, (1 - d) * .55)) P(fx + x, fy + y, d < .25 ? YELLOW : BROWN); }
        R(fx - 1, fy - 3, 2, 3, LRED); P(fx, fy - 4, YELLOW);
    }
}

static const char *const LION[] = { "......EEE...", ".....EE6EE..", "EEEEEEEEEE.E", "E.EEEEEEE..E", "..EEEEEEEEE.", "..E.E...E.E.", ".EE.EE.EE.EE" };
static const char *const DRAGON[] = { "..........EE", ".........EE.", "E........E..", "E.......EE..", ".EEEEEEEEE..", "..EEEEEEE...", "..E.E..E.E..", ".EE.EE.EE.EE" };

static void lapis(int k, int light) {
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int row = y / (6 * k), u = x + (row & 1) * 5 * k, b = u / (10 * k);
            unsigned s = row * 7919u + b * 104729u;
            int c = (y % (6 * k) >= 5 * k || u % (10 * k) < 1) ? BLUE : (rand_r(&s) % 9 == 0) ? CYAN : LBLUE;
            if (c != BLUE && light && (y % (6 * k) == 0)) c = LCYAN;
            P(x, y, c == LBLUE ? dither(x, y, LBLUE, BLUE, .15 + .35 * y / H) : c);
        }
}

static void beast(const char *const *art, int rows, int x, int y, int k, int flip, int c2) {
    for (int j = 0; j < rows; j++)
        for (int i = 0; i < 12; i++) { char ch = art[j][flip ? 11 - i : i]; if (ch != '.') R(x + i * k, y + j * k, k, k, ch == 'E' ? dither(i, j, c2, YELLOW, .8) : BROWN); }
}

static void gate(void) {
    lapis(2, 0);
    int cx = W / 2, hw = 62, top = H / 2 - 40, k = 3;
    for (int x = 0; x < W; x += 24) { R(x, 0, 14, 16, LCYAN); R(x, 0, 14, 2, WHITE); }
    for (int y = 20; y < 30; y++) for (int x = 0; x < W; x++) P(x, y, (x / 5) % 2 ? YELLOW : WHITE);
    R(0, 19, W, 1, BLUE); R(0, 30, W, 1, BLUE);
    for (int y = 0; y < H; y++)
        for (int x = cx - hw - 14; x <= cx + hw + 14; x++) {
            double d = hypot(x - cx, y < top ? y - top : 0);
            if (y < top - hw - 14) continue;
            if (d <= hw) P(x, y, y > H - 30 ? dither(x, y, BROWN, BLACK, .4) : dither(x, y, YELLOW, LRED, (y - top + hw) / (double)(H - top + hw)));
            else if (d <= hw + 12) P(x, y, ((x + y) / 6) % 2 ? YELLOW : BROWN);
        }
    for (int s = 0; s < 2; s++)
        for (int col = 0; cx - 130 - col * 90 > -40; col++)
            for (int row = 0; 52 + row * 52 < H - 60; row++) {
                int x = s ? cx + 96 + col * 90 : cx - 132 - col * 90;
                if ((row + col) & 1) beast(DRAGON, 8, x, 50 + row * 52, k, s, WHITE); else beast(LION, 7, x, 52 + row * 52, k, s, WHITE);
            }
    for (int y = H - 30; y < H; y++) for (int x = 0; x < W; x++) if (abs(x - cx) > hw + 12) P(x, y, dither(x, y, BROWN, BLACK, (y - H + 30) / 40.0 + .2));
    for (int x = 0; x < W; x += 16) if (abs(x + 6 - cx) > hw + 18) { R(x + 4, H - 36, 8, 2, WHITE); R(x + 6, H - 38, 4, 6, WHITE); P(x + 7, H - 36, YELLOW); P(x + 8, H - 36, YELLOW); }
}

static void garden(void) {
    static const Stop sky[] = { { 0, LBLUE }, { .5, LCYAN }, { 1, WHITE } };
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) P(x, y, ramp(x, y, sky, 3, (double)y / (H - 40)));
    for (int k = 0; k < 9; k++) {
        double cx = RND() * W, cy = 24 + RND() * H * .3;
        for (int q = 0; q < 6; q++) { double ox = cx + (q - 3) * 11, r = 6 + RND() * 9; for (int y = -r; y < r * .5; y++) for (int x = -r; x < r; x++) if (hypot(x, y) < r) P(ox + x, cy + y, WHITE); }
    }
    int tiers = 5, th = (H - 120) / tiers;
    for (int i = 0; i < tiers; i++) {
        int top = H - 30 - (i + 1) * th, hw = W * (.46 - i * .075), cx = W / 2;
        for (int y = top; y < top + th; y++) for (int x = cx - hw; x < cx + hw; x++) P(x, y, (y - top) % 8 == 7 || (x + ((y - top) / 8 % 2) * 8) % 16 == 0 ? BROWN : dither(x, y, YELLOW, BROWN, .25 + (x - cx + hw) / (4.0 * hw)));
        for (int x = cx - hw + 14; x < cx + hw - 24; x += 38) { for (int y = top + 14; y < top + th; y++) for (int q = 0; q < 16; q++) if (hypot(q - 8, y < top + 22 ? y - top - 22 : 0) < 8) P(x + q, y, dither(x, y, BLACK, RED, .2)); }
        for (int x = cx - hw - 4; x < cx + hw + 4; x += 3) {
            int l = 6 + RND() * 20;
            double fat = 3 + RND() * 4;
            for (int y = -fat; y < fat; y++) for (int q = -fat; q < fat; q++) if (hypot(q, y) < fat) P(x + q, top - 3 + y, (q + y) & 1 ? GREEN : RND() < .1 ? LRED : LGREEN);
            for (int y = 0; y < l; y++) if (RND() < .8) P(x + sin(y * .6 + x) * 1.5, top + y, y & 1 ? GREEN : LGREEN);
        }
    }
    for (int y = H - 30; y < H; y++) for (int x = 0; x < W; x++) P(x, y, dither(x, y, LBLUE, BLUE, .3 + .4 * sin(x * .05 + y) * sin(y * .8)));
}

static void tablet(void) {
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) P(x, y, dither(x, y, BROWN, YELLOW, .30 + .12 * sin(x / 60.0) * cos(y / 47.0)));
    for (int y = 26, row = 0; y < H - 20; y += 26, row++) {
        R(0, y + 18, W, 1, BROWN);
        for (int x = 20; x < W - 24;) {
            int k = rand_r(&seed) % 6;
            if (k == 5) { x += 14; continue; }
            for (int pass = 1; pass >= 0; pass--) {
                int c = pass ? YELLOW : RED, ox = x + pass, oy = y + pass;
                if (k == 0 || k == 3) { R(ox, oy, 10, 2, c); R(ox + 2, oy + 2, 6, 2, c); R(ox + 4, oy + 4, 2, 10, c); }
                if (k == 1 || k == 3) { R(ox, oy + 5, 2, 10, c); R(ox + 2, oy + 7, 2, 6, c); R(ox + 4, oy + 9, 12, 2, c); }
                if (k == 2 || k == 4) { for (int q = 0; q < 6; q++) { R(ox + 6 - q, oy + 2 + q, 3, 1, c); R(ox + 1 + q, oy + 8 + q, 3, 1, c); } }
            }
            x += k == 1 || k == 3 ? 20 : 14;
        }
    }
}

static void waves(void) {
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            double v = sin(x / 38.0 + sin(y / 23.0) * 2) + sin(y / 17.0 + x / 90.0);
            P(x, y, v > 1.1 ? dither(x, y, LCYAN, WHITE, (v - 1.1) * .8) : v > 0 ? dither(x, y, LBLUE, CYAN, v / 1.1) : dither(x, y, LBLUE, BLUE, -v / 2));
        }
}

void wall_paint(uint8_t *px, int w, int h, const char *name) {
    B = px; W = w; H = h; seed = 7;
    if (!strcmp(name, "night")) scene(1);
    else if (!strcmp(name, "gate")) gate();
    else if (!strcmp(name, "garden")) garden();
    else if (!strcmp(name, "bricks")) lapis(3, 1);
    else if (!strcmp(name, "tablet")) tablet();
    else if (!strcmp(name, "waves")) waves();
    else if (!strcmp(name, "plain")) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) P(x, y, dither(x, y, BLUE, BLACK, .25 + .5 * y / H));
    else if (!strcmp(name, "stars")) {
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { double v = sin(x / 170.0 + y / 90.0) * sin(x / 60.0 - y / 140.0); P(x, y, dither(x, y, BLACK, v > 0 ? BLUE : PURPLE, fabs(v) * .45)); }
        stars(W * H / 420, H, 1);
    } else if (strchr(name, '/')) {
        const char *n = strrchr(name, ':');             /* /path/picture.png or tile:/path/picture.png */
        Pic p;
        if (!pic_load(n ? n + 1 : name, &p)) { scene(0); return; }
        uint8_t *t;
        if (n || (p.w < W / 3 && p.h < H / 3)) {
            int tw = p.w, th = p.h;
            while (tw > 320) { tw /= 2; th /= 2; }
            if (th < 1) th = 1;
            t = malloc(tw * th);
            pic_dither(&p, tw, th, t, 0);
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) B[y * W + x] = VGAC(t[(y % th) * tw + x % tw]);
        } else {                                        /* fill the screen, cutting off what sticks out */
            Pic c = { p.w, p.h, p.px };
            int ox = 0, oy = 0;
            if ((long)p.w * H > (long)p.h * W) { c.w = (long)p.h * W / H; ox = (p.w - c.w) / 2; } else { c.h = (long)p.w * H / W; oy = (p.h - c.h) / 2; }
            if (c.w < 1) c.w = 1;
            if (c.h < 1) c.h = 1;
            c.px = malloc((size_t)c.w * c.h * 4);
            for (int y = 0; y < c.h; y++) memcpy(c.px + (size_t)y * c.w, p.px + (size_t)(y + oy) * p.w + ox, c.w * 4);
            t = malloc((size_t)W * H);
            pic_dither(&c, W, H, t, 2);
            for (int k = 0; k < W * H; k++) B[k] = VGAC(t[k]);
            free(c.px);
        }
        free(t);
        free(p.px);
    } else scene(0);
}
