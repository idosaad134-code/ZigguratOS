/* The first thing people see: a short tour that also sets the time zone, keyboard and colours. */
#include "z16.h"
#include <math.h>
#include <time.h>
#include <unistd.h>

static void swatch(int x, int y, int w, int h, int i) {     /* a tiny desktop in the colours of theme i */
    uint32_t u[16], p[16], all[32];
    theme_colours(i, u, p);
    memcpy(all, u, 64);
    memcpy(all + 16, p, 64);
    uint32_t *px = malloc((size_t)w * h * zscale * zscale * 4);
    for (int b = 0; b < h * zscale; b++)
        for (int a = 0; a < w * zscale; a++) {
            int X = a / zscale, Y = b / zscale, c;
            c = 16 + dither(X, Y, Y < h / 3 ? BLUE : PURPLE, Y < h / 3 ? PURPLE : YELLOW, (Y % (h / 3)) / (h / 3.0));
            if (Y > h - 10) c = 16 + BROWN;
            int tx = abs(X - w * 3 / 4), ty = h - 10 - Y;
            if (ty > 0 && ty < 20 && tx < 22 - ty / 4 * 4) c = 16 + (ty % 4 ? BROWN : YELLOW);
            if (Y < 5) c = Y == 4 ? BLUE : WHITE;
            if (Y >= h - 5) c = BLUE;
            if (X > 6 && X < w * 6 / 10 && Y > 11 && Y < h - 14) { c = WHITE; if (X == 7 || X == w * 6 / 10 - 1 || Y == 12 || Y == h - 15) c = BLUE; else if (Y > 15 && Y % 4 == 0 && X > 10 && X < w * 6 / 10 - 5 - (Y * 7) % 12) c = Y % 8 ? RED : BLUE; }
            px[b * w * zscale + a] = all[c];
        }
    /* drawn straight on the window, because these colours are not the current ones */
    Win *v = zg;
    for (int b = 0; b < h * zscale; b++) memcpy(v->rgb + ((size_t)(y * zscale + b) - v->ry) * v->rw + x * zscale - v->rx, px + (size_t)b * w * zscale, w * zscale * 4);
    free(px);
}

static void label(int x, int y, const char *s, int on) {    /* letters on the colour picture */
    Win *v = zg, w = { .w = ulen(s) * 8 + 6, .h = 11 };
    w.px = malloc(w.w * w.h);
    zg = &w;
    rect(0, 0, w.w, w.h, on ? HBG : WHITE);
    text(3, 2, s, on ? HFG : BLUE, CLEAR);
    for (int b = 0; b < w.h * zscale; b++) for (int a = 0; a < w.w * zscale; a++) v->rgb[((size_t)(y * zscale + b) - v->ry) * v->rw + (x - w.w / 2) * zscale + a - v->rx] = colour_rgb(w.px[b / zscale * w.w + a / zscale]);
    free(w.px);
    zg = v;
}

int welcome_main(int argc, char **argv) {
    (void)argc; (void)argv;
    enum { W = 400, H = 262, N = 6 };
    z_init();
    Win *v = z_app("welcome", "Welcome", "logo", W, H, Z_FIXED);
    int page = 0, last = -1;
    char zone[120] = "", keys[120] = "", net[200] = "", o[300];
    long t0 = z_ms(), asked = 0;
    Ev e = { .type = EV_TICK };
    for (;;) {
        int next = 0, again = 0;
        zg = v;
        ui = &e;
        if (page == 2 && (last != 2 || e.type == EV_THEME)) {
            uint32_t *all = calloc((size_t)(W - 20) * zscale * 160 * zscale, 4);
            for (size_t i = 0; i < (size_t)(W - 20) * zscale * 160 * zscale; i++) all[i] = colour_rgb(WHITE);
            z_rgb(v, 10, 46, (W - 20) * zscale, 160 * zscale, all);
            free(all);
            for (int i = 0; i < 6; i++) { int x = 18 + i % 3 * 124, y = 50 + i / 3 * 80; swatch(x, y, 110, 58, i); label(x + 55, y + 61, theme_title(i), theme_now() == i); }
            v->full = 1;
        } else if (page != 2 && last == 2) z_rgb(v, 0, 0, 0, 0, NULL);
        if (page != last) { asked = 0; last = page; }
        if (z_ms() > asked) {
            sh_out(o, sizeof o, "timedatectl show -p Timezone --value 2>/dev/null || cat /etc/timezone"); o[strcspn(o, "\n")] = 0; snprintf(zone, sizeof zone, "%s", o);
            sh_out(o, sizeof o, "cat ~/.config/keyboards 2>/dev/null || cat /etc/ziggurat-keyboards"); o[strcspn(o, "\n")] = 0; snprintf(keys, sizeof keys, "%s", o);
            if (page == 3) { sh_out(o, sizeof o, "nmcli -t -f NAME,TYPE con show --active 2>/dev/null | grep -v ':loopback' | head -1"); o[strcspn(o, "\n")] = 0; snprintf(net, sizeof net, "%s", o); char *c = strrchr(net, ':'); if (c) *c = 0; }
            asked = z_ms() + 3000;
        }
        rect(0, 0, W, H, WHITE);
        double t = (z_ms() - t0) / 1000.0;
        static const char *const head[] = { "Welcome to Uruk", "Where are you?", "Pick your colours", "The internet", "Good to know", "That's it!" };
        if (page) { bigtext(16, 12, head[page], PURPLE, 2); wedges(16, 32, W - 32, LGRAY, page + 2); }
        if (page == 0) {
            for (int y = 0; y < 150; y++) for (int x = 0; x < W; x++) { double p = y / 150.0 * 4; int k = p; static const int c[] = { BLACK, BLUE, PURPLE, LRED, YELLOW }; if (k > 3) k = 3; pset(x, y, PIC(dither(x, y, c[k], c[k + 1], p - k))); }
            unsigned s = 5;
            for (int i = 0; i < 70; i++) { int a = rand_r(&s) % W, b = rand_r(&s) % 80; if (sin(t * 3 + i) > -.5) pset(a, b, PIC(i % 5 ? WHITE : YELLOW)); }
            int rows = t * 14;                  /* the temple builds itself */
            for (int r = 0; r < rows && r < 21; r++) { int hw = 130 - r / 3 * 17, y = 150 - (r + 1) * 5; for (int j = 0; j < 5; j++) for (int x = -hw; x < hw; x++) pset(W / 2 + x, y + j, PIC(j == 4 || (x + 200 + (r & 1) * 6) % 12 == 0 ? BLACK : dither(x + 200, y + j, YELLOW, BROWN, .45 + x / (double)hw * .45))); if (r % 3 == 2) rect(W / 2 - hw - 1, y - 1, 2 * hw + 2, 1, PIC(YELLOW)); int w = 8 + (21 - r) / 3; for (int j = 0; j < 5; j++) rect(W / 2 - w, y + j, 2 * w, 1, PIC(j % 3 ? LGRAY : DGRAY)); }
            if (rows > 22) { rect(W / 2 - 15, 28, 30, 17, PIC(BROWN)); rect(W / 2 - 17, 26, 34, 2, PIC(YELLOW)); rect(W / 2 - 4, 33, 8, 12, PIC(LCYAN)); }
            for (int d = 1; d >= 0; d--) bigtext(W / 2 - 10 * 12 + d * 2, 6 + d * 2, "ZigguratOS", PIC(d ? BLACK : WHITE), 3);
            bigtext(16, 160, head[0], PURPLE, 2);
            text(16, 184, "Uruk was the first big city. People learned to", BLUE, CLEAR);
            text(16, 195, "write there. It's also the name of this version.", BLUE, CLEAR);
            text(16, 212, "A few short questions, and you're ready to go.", BLUE, CLEAR);
        } else if (page == 1) {
            text(16, 52, "Your time zone", RED, CLEAR);
            text(32, 66, zone, BLUE, CLEAR);
            time_t now = time(NULL);
            strftime(o, sizeof o, "%H:%M on %A %d %B", localtime(&now));
            textf(32, 78, DGRAY, "It is %s there.", o);
            if (button(32, 92, "Pick a city", WHITE, BLUE)) { pick_city(); asked = 0; again = 1; }
            text(16, 124, "Your keyboard", RED, CLEAR);
            text(32, 138, keys, BLUE, CLEAR);
            text(32, 150, "Alt+Shift switches between two languages.", DGRAY, CLEAR);
            if (button(32, 164, "Pick a language", WHITE, BLUE)) { pick_keyboards(); asked = 0; again = 1; }
        } else if (page == 2) {
            for (int i = 0; i < 6; i++) {
                int x = 18 + i % 3 * 124, y = 50 + i / 3 * 80;
                if (hit(x - 3, y - 3, 116, 76)) { theme_set(theme_name(i)); last = -1; again = 1; }
            }
        } else if (page == 3) {
            icon_big(20, 54, "wifi", 3);
            text(84, 58, net[0] ? "You are online." : "Not connected yet.", net[0] ? GREEN : RED, CLEAR);
            if (net[0]) textn(84, 72, net, 36, BLUE, CLEAR); else text(84, 72, "Pick your WiFi, or plug in a cable.", BLUE, CLEAR);
            if (button(84, 90, "Open WiFi", WHITE, BLUE)) launch("zigui wifi");
            text(20, 126, "Sound comes out of the wrong place?", RED, CLEAR);
            text(20, 138, "Pick your speakers here.", BLUE, CLEAR);
            if (button(20, 152, "Open Sound", WHITE, BLUE)) launch("zigui sound");
        } else if (page == 4) {
            static const char *const k[][2] = { { "Win", "The MENU. Type to find things." }, { "Win + 1 2 3 4", "Four desktops for your windows." }, { "Win + arrows", "Half screen, full screen." }, { "Alt + Tab", "The next window." }, { "Win + L", "Lock the screen." }, { "PrtSc", "A picture of the screen." }, { "Right-click", "On the desktop, files, bars." } };
            for (int i = 0; i < 7; i++) { rect(16, 48 + i * 17, 112, 13, i & 1 ? LGRAY : HBG); text(22, 51 + i * 17, k[i][0], i & 1 ? BLACK : HFG, CLEAR); text(136, 51 + i * 17, k[i][1], BLUE, CLEAR); }
            text(16, 174, "Windows and its files are safe: ZigguratOS", GREEN, CLEAR);
            text(16, 185, "never writes to the disks inside your PC,", GREEN, CLEAR);
            text(16, 196, "only to its own USB stick.", GREEN, CLEAR);
        } else {
            text(16, 52, "Where to go first?", RED, CLEAR);
            static const char *const g[][3] = { { "web", "Look around on the internet", "web" }, { "studio", "Write your first program", "zigui studio" }, { "pigment", "Paint something", "zigui pigment" }, { "market", "Get games and apps", "zigui market" }, { "control", "Change every little thing", "zigui control" } };
            for (int i = 0; i < 5; i++) { int y = 66 + i * 24, h = over(16, y, W - 32, 22); if (h) rect(16, y, W - 32, 22, HBG); icon(22, y + 3, g[i][0]); text(48, y + 7, g[i][1], h ? HFG : BLUE, CLEAR); if (hit(16, y, W - 32, 22)) { launch(g[i][2]); next = 9; } }
        }
        rect(0, H - 26, W, 1, BLUE);
        for (int i = 0; i < N; i++) rect(16 + i * 12, H - 16, 7, 7, i == page ? RED : i < page ? PURPLE : LGRAY);
        if (page && button(W - 84 - bwidth("Back"), H - 20, "Back", WHITE, DGRAY)) { page--; again = 1; }
        if (button(W - 12 - bwidth(page == N - 1 ? "Finish" : "Next") + 6, H - 20, page == N - 1 ? "Finish" : "Next", WHITE, GREEN)) next = 1;
        if (page == 0 && button(96, H - 20, "Skip", WHITE, DGRAY)) next = 9;
        z_present(v);
        if (e.type == EV_KEY) { if (e.key == XK_Return || e.key == XK_Right) next = 1; if (e.key == XK_Left && page) { page--; again = 1; } if (e.key == XK_Escape) next = 9; }
        if (e.type == EV_CLOSE) next = 9;
        if (next == 9 || (next && page == N - 1)) { sh_out(o, sizeof o, "touch ~/.config/ziggurat-setup-done"); return 0; }
        if (next) { page++; again = 1; }
        if (again || e.type == EV_DOWN) { e.type = EV_TICK; continue; }
        z_next(page == 0 ? 60 : 500, &e);
    }
}
