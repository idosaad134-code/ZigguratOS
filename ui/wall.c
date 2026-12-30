/* Draws the desktop background to fit any screen: a stepped temple at sunset. */
#include "z16.h"
#include <math.h>
#include <X11/Xatom.h>

static int W, H;

static int sky(int x, int y, double t) {
    static const struct { double p; int c; } g[] = { { 0, BLACK }, { .22, BLUE }, { .5, PURPLE }, { .74, LRED }, { .93, YELLOW }, { 1, WHITE } };
    for (int i = 0; i < 5; i++)
        if (t <= g[i + 1].p) return dither(x, y, g[i].c, g[i + 1].c, (t - g[i].p) / (g[i + 1].p - g[i].p));
    return WHITE;
}

static void palm(int x, int base, int height, int lean) {
    for (int i = 0; i < height; i++) {
        double t = (double)i / height;
        rect(x + (int)(lean * t * t) - 1, base - i, t < .5 ? 3 : 2, 1, BLACK);
    }
    static const int ang[] = { -160, -135, -100, -70, -40, -15, 10, 170 };
    for (int k = 0; k < 8; k++)
        for (int d = 0; d < height * .55; d++) {
            double a = ang[k] * M_PI / 180;
            rect(x + lean + cos(a) * d, base - height + sin(a) * d + d * d / (height * .95), 2, 2, BLACK);
        }
}

static void temple(int cx, int base) {
    enum { TIERS = 6, TH = 24, HALF = 190, SHRINK = 28 };
    for (int i = 0; i < TIERS; i++) {
        int hw = HALF - i * SHRINK, top = base - (i + 1) * TH;
        for (int y = top; y < top + TH; y++)
            for (int x = cx - hw; x < cx + hw; x++) {
                double side = (x - (cx - hw)) / (2.0 * hw);
                int row = (y - top) / 6, brick = x + 7 * (row & 1), c;
                if ((y - top) % 6 == 5 || brick % 14 == 0) c = dither(x, y, BROWN, BLACK, .45 + side * .5);
                else c = dither(x, y, YELLOW, BROWN, (((x - cx + 2000) / 20) & 1 ? .55 : .3) + side * .75);
                pset(x, y, c);
            }
        rect(cx - hw - 2, top, 2 * hw + 4, 2, YELLOW);
        rect(cx - hw - 2, top + 2, 2 * hw + 4, 1, BLACK);
    }
    int top = base - TIERS * TH;
    for (int y = top - 26; y < top; y++)
        for (int x = cx - 26; x < cx + 26; x++) pset(x, y, dither(x, y, YELLOW, BROWN, .35 + (x - cx + 26) / 90.0));
    rect(cx - 30, top - 30, 60, 4, YELLOW);
    rect(cx - 30, top - 26, 60, 1, BLACK);
    for (int y = top; y < base; y++) {
        static const int step[] = { WHITE, LGRAY, DGRAY };
        int w = 11 + (y - top) / 14;
        rect(cx - w - 4, y, 4, 1, YELLOW);
        rect(cx + w, y, 4, 1, BROWN);
        rect(cx - w, y, 2 * w, 1, step[(y - top) % 3]);
    }
    rect(cx - 9, top - 20, 18, 20, BLACK);
    for (int y = top - 18; y < top; y++)
        for (int x = cx - 7; x < cx + 7; x++) pset(x, y, dither(x, y, LCYAN, WHITE, 1 - abs(x - cx) / 8.0));
}

int wall_main(int argc, char **argv) {
    (void)argc; (void)argv;
    z_init();
    W = zlw + 1;
    H = zlh + 1;
    Win *v = z_open("wall", "wall", 0, 0, W, H, Z_POPUP);        /* never shown: just a surface */
    int cx = W / 2, base = H - 32, horizon = base - 28;
    unsigned seed = 7;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) pset(x, y, sky(x, y, y < horizon ? (double)y / horizon : 1));
#define RND() ((rand_r(&seed) % 10000) / 10000.0)
    for (int i = 0; i < W * H / 2600; i++) {
        static const int star[] = { WHITE, WHITE, LCYAN, YELLOW };
        int x = RND() * W, y = pow(RND(), 1.6) * horizon * .55, c = star[rand_r(&seed) % 4];
        pset(x, y, c);
        if (RND() < .12) { pset(x + 1, y, c); pset(x - 1, y, c); pset(x, y + 1, c); pset(x, y - 1, c); }
    }
    int r = 118, sy = base - 120;
    for (int y = sy - r; y <= sy + r; y++)
        for (int x = cx - r; x <= cx + r; x++) {
            double d = hypot(x - cx, y - sy);
            if (d <= r) pset(x, y, dither(x, y, YELLOW, WHITE, 1 - d / r));
        }
    for (int x = 0; x < W; x++) {
        int d1 = horizon - (int)(16 + 11 * sin(x / 71.0) + 6 * sin(x / 29.0 + 1));
        int d2 = horizon + (int)(6 * sin(x / 97.0 + 2) + 3 * sin(x / 41.0));
        for (int y = d1; y < H; y++)
            pset(x, y, y < d2 ? dither(x, y, LRED, RED, (y - d1) / 26.0 + .25) : dither(x, y, BROWN, BLACK, (double)(y - d2) / (H - d2 + 1) * .95));
    }
    temple(cx, base);
    for (int y = base; y < H; y++) {
        int half = 18 + (y - base) * 2.2;
        for (int x = cx - half; x < cx + half; x++) pset(x, y, dither(x, y, LGRAY, BROWN, (double)(y - base) / (H - base + 1) * .8));
    }
    palm(cx - 222, base + 10, 74, -12);
    palm(cx - 204, base + 16, 52, 10);
    palm(cx + 214, base + 12, 66, 13);

    int scr = DefaultScreen(zd);
    XSetCloseDownMode(zd, RetainPermanent);
    Pixmap p = XCreatePixmap(zd, zroot, DisplayWidth(zd, scr), DisplayHeight(zd, scr), DefaultDepth(zd, scr));
    GC g = XCreateGC(zd, p, 0, NULL);
    XSetForeground(zd, g, 0);
    XFillRectangle(zd, p, g, 0, 0, DisplayWidth(zd, scr), DisplayHeight(zd, scr));
    z_present(v);                                               /* fills v->img */
    XPutImage(zd, p, g, v->img, 0, 0, zmx, zmy, W * zscale, H * zscale);
    Atom a = XInternAtom(zd, "_XROOTPMAP_ID", False);
    XChangeProperty(zd, zroot, a, XA_PIXMAP, 32, PropModeReplace, (unsigned char *)&p, 1);
    XSetWindowBackgroundPixmap(zd, zroot, p);
    XClearWindow(zd, zroot);
    XDestroyWindow(zd, v->id);
    XSync(zd, False);
    return 0;
}
