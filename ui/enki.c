/* Enki: about this PC, and a test of all its parts. (Enki was the god of knowledge.) */
#include "z16.h"
#include <math.h>
#include <unistd.h>

static void sky(int x, int y, int w, int h, double t) {
    static const int c[] = { BLACK, BLUE, PURPLE, LRED, YELLOW };
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) { double p = pow((double)j / h, .9) * 4; int k = p; if (k > 3) k = 3; pset(x + i, y + j, PIC(dither(i, j, c[k], c[k + 1], p - k))); }
    unsigned s = 9;
    for (int k = 0; k < 40; k++) { int a = rand_r(&s) % w, b = rand_r(&s) % (h / 2); if (sin(t * 2 + k) > -.4) pset(x + a, y + b, PIC(k % 5 ? WHITE : YELLOW)); }
    int cx = x + w / 2, base = y + h, r = 34, cy = base - 30;
    for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++) if (hypot(i, j) <= r && cy + j < base) pset(cx + i, cy + j, PIC(dither(cx + i, cy + j, YELLOW, WHITE, .6 - hypot(i, j) / r * .5)));
    for (int k = 0; k < 6; k++) { int hw = 70 - k * 11, ty = base - (k + 1) * 9; for (int j = 0; j < 9; j++) for (int i = -hw; i < hw; i++) pset(cx + i, ty + j, PIC(j == 0 ? YELLOW : (j % 4 == 3 || (i + (j / 4) * 5 + 100) % 10 == 0) ? BLACK : dither(cx + i, ty + j, YELLOW, BROWN, .5 + i / (double)hw * .45))); }
    for (int j = 0; j < 54; j++) rect(cx - 5 - j / 18, base - 54 + j, 10 + j / 9, 1, PIC(j % 3 ? LGRAY : DGRAY));
    rect(cx - 12, base - 64, 24, 10, PIC(BROWN)); rect(cx - 14, base - 66, 28, 2, PIC(YELLOW)); rect(cx - 3, base - 62, 6, 8, PIC(LCYAN));
}

int enki_main(int argc, char **argv) {
    enum { W = 380, H = 270 };
    static const char *const names[] = { "This PC", "Test it", "Thanks", NULL };
    static Job j;
    int tab = argc > 1 ? atoi(argv[1]) : 0, shown = 0;
    long t0 = 0;
    char ver[100] = "ZigguratOS";
    Win *v = z_app("enki", "Enki", "enki", W, H, Z_FIXED);
    FILE *f = fopen("/etc/os-release", "r");
    char l[200];
    while (f && fgets(l, sizeof l, f)) if (sscanf(l, "PRETTY_NAME=\"%99[^\"]", ver) == 1) {}
    if (f) fclose(f);
    const char *a[] = { "/usr/local/lib/ziggurat/hardware", NULL };
    job_start(&j, a);
    Ev e = { .type = EV_TICK };
    for (;;) {
        zg = v;
        ui = &e;
        int was = tab;
        rect(0, 0, W, H, WHITE);
        tab = tabs(6, 4, names, tab);
        rect(0, 18, W, 1, BLUE);
        if (tab == 1 && was != 1) { shown = 0; t0 = z_ms(); if (j.state != JOB_RUNNING) { j.state = JOB_IDLE; job_start(&j, a); } }
        char *cp = strdup(j.state == JOB_DONE ? j.out : ""), *ctx;
        if (tab == 0) {
            sky(8, 24, W - 16, 100, z_ms() / 1000.0);
            for (int d = 1; d >= 0; d--) bigtext(20 + d, 32 + d, ver, PIC(d ? BLACK : WHITE), ulen(ver) * 16 < W - 40 ? 2 : 1);
            static const char *const want[][2] = { { "pc", "PC" }, { "cpu", "Processor" }, { "memory", "Memory" }, { "graphics", "Graphics" }, { "screen", "Screen" } };
            int y = 130;
            for (int k = 0; k < 5; k++) {
                char *q = strdup(cp);
                int got = 0;
                for (char *s = strtok_r(q, "\n", &ctx); s; s = strtok_r(NULL, "\n", &ctx)) if (!strncmp(s, want[k][0], strlen(want[k][0])) && s[strlen(want[k][0])] == '|') { char *n = s + strlen(want[k][0]) + 1, *c = strchr(n, '|'); if (c) *c = 0; text(12, y, got ? "" : want[k][1], RED, CLEAR); textn(92, y, n, (W - 100) / 8, BLUE, CLEAR); y += 12; if (++got == 2) break; }
                free(q);
            }
            if (j.state != JOB_DONE) text(12, y, "Looking ...", PURPLE, CLEAR);
            char o[200];
            static char kern[120];
            if (!kern[0]) { sh_out(o, sizeof o, "uname -r"); o[strcspn(o, "\n")] = 0; snprintf(kern, sizeof kern, "%s", o); }
            text(12, y, "Linux", RED, CLEAR);
            text(92, y, kern, BLUE, CLEAR);
            y += 12;
            text(12, y, "Saving", RED, CLEAR);
            text(92, y, access("/run/ziggurat/nosave", F_OK) ? access("/run/ziggurat/locked", F_OK) ? "Yes, on the USB stick" : "Yes, protected with your password" : "No: changes are gone after a restart", BLUE, CLEAR);
            int x = 10;
            if (tool(&x, H - 19, "All settings", BLUE)) launch("zigui control");
            if (tool(&x, H - 19, "Watchtower", BLUE)) launch("zigui watch 4");
            if (tool(&x, H - 19, "Report for help", DGRAY)) launch("report; zigui say Report 'Report.txt is in your Home folder.' enki");
        } else if (tab == 1) {
            int n = 0, bad = 0, y = 26;
            if (j.state == JOB_DONE && z_ms() - t0 > shown * 90) shown++;
            for (char *s = strtok_r(cp, "\n", &ctx); s && n < shown && n < 21; s = strtok_r(NULL, "\n", &ctx), n++) {
                char *f2[4] = { s, "", "", "" };
                for (int i = 1; i < 4; i++) { char *c = strchr(f2[i - 1], '|'); if (!c) break; *c = 0; f2[i] = c + 1; }
                int b = !strcmp(f2[3], "bad"), no = !strcmp(f2[3], "none");
                bad += b;
                char nm[40];
                static const char *const nice_[][2] = { { "pc", "PC" }, { "cpu", "Processor" }, { "wifi", "WiFi" }, { "cable", "Network" }, { "start", "Starts by" } };
                snprintf(nm, sizeof nm, "%c%s", f2[0][0] & 0xDF, f2[0] + 1);
                for (int i = 0; i < 5; i++) if (!strcmp(f2[0], nice_[i][0])) strcpy(nm, nice_[i][1]);
                text(8, y, b ? "[!!]" : no ? "[--]" : "[OK]", b ? RED : no ? DGRAY : GREEN, CLEAR);
                text(46, y, nm, PURPLE, CLEAR);
                textn(122, y, f2[1], (W - 130) / 8, BLUE, CLEAR);
                y += 10;
            }
            if (j.state != JOB_DONE) text(8, y, "Testing ...", PURPLE, CLEAR);
            else if (shown > n) {
                rect(0, H - 34, W, 14, bad ? RED : GREEN);
                text(8, H - 31, bad ? "Some parts have no driver. Please tell us with the button below." : "Everything that was found works.", WHITE, CLEAR);
            }
            int x = 8;
            if (tool(&x, H - 17, "Test again", GREEN)) { shown = 0; t0 = z_ms(); j.state = JOB_IDLE; job_start(&j, a); }
            if (tool(&x, H - 17, "Play a sound", PURPLE)) play_sound("test");
            if (tool(&x, H - 17, "Tell us about it", BLUE)) launch("report; web 'https://github.com/idosaad134-code/ZigguratOS/issues/new?template=hardware.yml'");
        } else {
            static const char *const t[] = { "ZigguratOS stands on the work of many people:", "", "Terry A. Davis, whose TempleOS showed how much", "beauty fits in 640 x 480 pixels and 16 colours.", "", "Linus Torvalds and everyone who works on Linux.", "The Debian and Ubuntu teams.", "Mozilla (Firefox), the Xfce team (window frames),",
                "Thomas E. Dickey (xterm), the mpv team.", "VileR, who saved the fonts of old PCs.", "", "And the people of Sumer, who wrote things down", "first, five thousand years ago." };
            for (int i = 0; i < 13; i++) text(12, 32 + i * 12, t[i], i == 2 || i == 3 ? RED : BLUE, CLEAR);
            wedges(12, 200, W - 24, BROWN, 3);
            wedges(12, 212, W - 24, BROWN, 8);
            int x = 10;
            if (tool(&x, H - 19, "Licences", DGRAY)) launch("zigui scribe /usr/share/doc");
            if (tool(&x, H - 19, "Website", BLUE)) launch("web https://github.com/idosaad134-code/ZigguratOS");
        }
        free(cp);
        z_present(v);
        if (e.type == EV_CLOSE || (e.type == EV_KEY && e.key == XK_Escape)) return 0;
        if (tab != was) { e.type = EV_TICK; continue; }
        z_next(tab == 0 ? 120 : tab == 1 ? 50 : 1000, &e);
    }
}
