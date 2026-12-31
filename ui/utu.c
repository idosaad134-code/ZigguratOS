/* Utu: clock, world clock, calendar, stopwatch and timer. (Utu was the god of the sun and of justice.) */
#include "z16.h"
#include <math.h>
#include <time.h>

static void hand(double cx, double cy, double turn, double len, int thick, int c) {
    double a = turn * 2 * M_PI, x = cx + sin(a) * len, y = cy - cos(a) * len;
    for (int i = -thick / 2; i <= thick / 2; i++) for (int j = -thick / 2; j <= thick / 2; j++) line(cx + i, cy + j, x + i, y + j, c);
}
static void face(int cx, int cy, int r, const struct tm *t, double frac) {
    for (int k = 0; k < 16; k++) { double a = k * M_PI / 8, l = r + (k & 1 ? 8 : 16); for (int w = -3; w <= 3; w++) { double b = a + w * .02; line(cx + sin(b) * r, cy - cos(b) * r, cx + sin(a) * l, cy - cos(a) * l, PIC(k & 1 ? BROWN : YELLOW)); } }
    for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++) { double d = hypot(x, y); if (d <= r) pset(cx + x, cy + y, PIC(d > r - 3 ? BROWN : dither(x + 500, y + 500, WHITE, YELLOW, d / r * .35))); }
    for (int i = 0; i < 60; i++) { double a = i * M_PI / 30; int l = i % 5 ? 2 : 5; line(cx + sin(a) * (r - 5), cy - cos(a) * (r - 5), cx + sin(a) * (r - 5 - l), cy - cos(a) * (r - 5 - l), PIC(BLACK)); }
    for (int i = 1; i <= 12; i++) { char b[12]; sprintf(b, "%d", i); double a = i * M_PI / 6; text(cx + sin(a) * (r - 17) - strlen(b) * 4 + .5, cy - cos(a) * (r - 17) - 3.5, b, PIC(BLUE), CLEAR); }
    double s = t->tm_sec + frac, m = t->tm_min + s / 60, h = t->tm_hour % 12 + m / 60;
    hand(cx, cy, h / 12, r * .5, 3, PIC(BLACK));
    hand(cx, cy, m / 60, r * .72, 1, PIC(BLACK));
    hand(cx, cy, floor(s) / 60, r * .78, 0, PIC(RED));
    rect(cx - 2, cy - 2, 5, 5, PIC(RED));
}

static void big_time(int x, int y, long ms, int tenths, int k, int c) {
    char b[40];
    long s = ms / 1000;
    if (s >= 3600) snprintf(b, sizeof b, "%ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60); else snprintf(b, sizeof b, "%02ld:%02ld", s / 60, s % 60);
    if (tenths) sprintf(b + strlen(b), ".%02ld", ms / 10 % 100);
    bigtext(x - (int)strlen(b) * 4 * k, y, b, c, k);
}

int utu_main(int argc, char **argv) {
    static const char *const names[] = { "Clock", "World", "Calendar", "Stopwatch", "Timer", NULL };
    static const char *const zone[][2] = { { "Baghdad", "Asia/Baghdad" }, { "London", "Europe/London" }, { "New York", "America/New_York" }, { "Los Angeles", "America/Los_Angeles" }, { "São Paulo", "America/Sao_Paulo" }, { "Cairo", "Africa/Cairo" },
        { "Dubai", "Asia/Dubai" }, { "Delhi", "Asia/Kolkata" }, { "Singapore", "Asia/Singapore" }, { "Tokyo", "Asia/Tokyo" }, { "Sydney", "Australia/Sydney" }, { "Reykjavik", "Atlantic/Reykjavik" } };
    int tab = argc > 1 ? atoi(argv[1]) : 0, show = 0, nlap = 0, ring = 0;
    enum { W = 330, H = 250 };
    Win *v = z_app("utu", "Utu", "utu", W, H, Z_FIXED);
    long run = 0, base = 0, lap[8] = { 0 }, end = 0, left = 0, set = 5 * 60000L, beep = 0;
    char *home_tz = getenv("TZ") ? strdup(getenv("TZ")) : NULL;
    Ev e = { .type = EV_TICK };
    for (;;) {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        time_t t = ts.tv_sec;
        struct tm n = *localtime(&t);
        char b[100];
        long now = z_ms();
        zg = v;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        tab = tabs(6, 5, names, tab);
        rect(0, 19, W, 1, BLUE);
        int h12 = conf_int("clock12", 0);
        if (tab == 0) {
            face(92, 134, 66, &n, ts.tv_nsec / 1e9);
            strftime(b, sizeof b, h12 ? "%I:%M" : "%H:%M", &n);
            bigtext(196, 60, b, BLUE, 3);
            sprintf(b, ":%02d", n.tm_sec);
            text(300, 88, b, RED, CLEAR);
            strftime(b, sizeof b, "%A", &n);
            text(196, 102, b, PURPLE, CLEAR);
            strftime(b, sizeof b, "%d %B", &n);
            text(196, 116, b[0] == '0' ? b + 1 : b, BLUE, CLEAR);
            strftime(b, sizeof b, "%Y", &n);
            text(196, 130, b, BLUE, CLEAR);
            strftime(b, sizeof b, "Week %V, day %j", &n);
            text(196, 148, b, DGRAY, CLEAR);
            if (check(196, 170, "12 hours", h12)) { conf_set("clock12", h12 ? "0" : "1"); settings_changed(); }
            if (button(196, 190, "Time zone", WHITE, DGRAY)) pick_city();
            wedges(8, H - 12, W - 16, LGRAY, 11);
        } else if (tab == 1) {
            for (int i = 0; i < 12; i++) {
                int x = 8 + i % 3 * 106, y = 26 + i / 3 * 54;
                setenv("TZ", zone[i][1], 1);
                tzset();
                struct tm q = *localtime(&t);
                int day = q.tm_hour >= 6 && q.tm_hour < 19;
                frame(x, y, 102, 50, BLUE);
                rect(x + 1, y + 1, 100, 30, PIC(day ? LBLUE : BLACK));
                if (day) { for (int j = -5; j < 6; j++) for (int k = -5; k < 6; k++) if (hypot(j, k) < 5.4) pset(x + 94 + k, y + 8 + j, PIC(YELLOW)); }
                else { unsigned sd = i * 77 + 5; for (int j = 0; j < 14; j++) { int a = rand_r(&sd) % 98, c = rand_r(&sd) % 27; pset(x + 2 + a, y + 2 + c, PIC(j & 1 ? LGRAY : WHITE)); } }
                strftime(b, sizeof b, h12 ? "%I:%M" : "%H:%M", &q);
                bigtext(x + 6, y + 8, b, PIC(WHITE), 2);
                text(x + 5, y + 35, zone[i][0], BLUE, CLEAR);
                if (q.tm_mday != n.tm_mday) text(x + 90, y + 35, (q.tm_mday - n.tm_mday == 1 || q.tm_mday < n.tm_mday - 1) ? "+" : "-", RED, CLEAR);
            }
            if (home_tz) setenv("TZ", home_tz, 1); else unsetenv("TZ");
            tzset();
        } else if (tab == 2) {
            struct tm m = { .tm_year = n.tm_year, .tm_mon = n.tm_mon + show, .tm_mday = 1, .tm_hour = 12 };
            mktime(&m);
            strftime(b, sizeof b, "%B %Y", &m);
            bigtext(W / 2 - (int)strlen(b) * 8, 28, b, PURPLE, 2);
            if (button(8, 28, "◄", WHITE, BLUE) || (e.type == EV_KEY && e.key == XK_Left)) show--;
            if (button(W - 30, 28, "►", WHITE, BLUE) || (e.type == EV_KEY && e.key == XK_Right)) show++;
            static const char *const days[] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };
            int sunday = conf_int("week-sunday", 0), first = (m.tm_wday + (sunday ? 0 : 6)) % 7, mon = m.tm_mon;
            for (int i = 0; i < 7; i++) { const char *d = days[(i + (sunday ? 6 : 0)) % 7]; text(18 + i * 44, 52, d, d[0] == 'S' ? RED : DGRAY, CLEAR); }
            m.tm_mday -= first;
            for (int i = 0; i < 42; i++) {
                struct tm q = m;
                q.tm_mday += i;
                mktime(&q);
                int x = 10 + i % 7 * 44, y = 63 + i / 7 * 27, in = q.tm_mon == mon, today = q.tm_mday == n.tm_mday && q.tm_mon == n.tm_mon && q.tm_year == n.tm_year;
                if (today) rect(x, y, 42, 25, HBG);
                frame(x, y, 42, 25, in ? BLUE : LGRAY);
                sprintf(b, "%d", q.tm_mday);
                if (in) bigtext(x + 21 - (int)strlen(b) * 8, y + 5, b, today ? HFG : q.tm_wday % 6 == 0 ? RED : BLUE, 2); else text(x + 21 - (int)strlen(b) * 4, y + 9, b, LGRAY, CLEAR);
            }
            if (check(10, H - 14, "Week starts on Sunday", sunday)) conf_set("week-sunday", sunday ? "0" : "1");
            if (show && button(W - 70, H - 17, "Today", WHITE, GREEN)) show = 0;
        } else if (tab == 3) {
            long ms = run ? now - base : base;
            rect(20, 34, W - 40, 50, PIC(BLACK));
            big_time(W / 2, 47, ms, 1, 3, PIC(LGREEN));
            int sp = e.type == EV_KEY && e.key == XK_space;
            if (button(60, 96, run ? "Stop" : "Start", WHITE, run ? RED : GREEN) || sp) { if (run) { base = ms; run = 0; } else { base = now - base; run = 1; } }
            if (button(126, 96, "Lap", WHITE, run ? BLUE : LGRAY) && run) { memmove(lap + 1, lap, sizeof lap[0] * 7); lap[0] = ms; nlap++; }
            if (button(176, 96, "Back to 0", WHITE, DGRAY)) { run = base = nlap = 0; memset(lap, 0, sizeof lap); }
            for (int i = 0; i < 8 && i < nlap; i++) { long d = lap[i] - (i < 7 && i + 1 < nlap ? lap[i + 1] : 0); textf(50, 122 + i * 13, BLUE, "Lap %-3d %02ld:%02ld.%02ld    +%02ld:%02ld.%02ld", nlap - i, lap[i] / 60000, lap[i] / 1000 % 60, lap[i] / 10 % 100, d / 60000, d / 1000 % 60, d / 10 % 100); }
        } else {
            long ms = end ? end - now : left ? left : set;
            if (end && ms <= 0) { ms = 0; if (!ring) { ring = 1; beep = 0; notify("Timer", "Time is up!", "utu"); } }
            if (ring && now > beep) { play_sound("alarm"); beep = now + 2200; }
            rect(20, 34, W - 40, 50, PIC(ring && now / 400 % 2 ? RED : BLACK));
            big_time(W / 2, 43, ms + (end ? 999 : 0), 0, 4, PIC(ring ? YELLOW : LCYAN));
            if (end && !ring) { rect(20, 86, W - 40, 5, LGRAY); rect(20, 86, (W - 40) * (set - ms) / (set ? set : 1), 5, PURPLE); }
            static const int add[] = { 10, 60, 300, 600, 3600 };
            static const char *const lab[] = { "+10 s", "+1 min", "+5 min", "+10 min", "+1 h" };
            for (int i = 0, x = 20; i < 5; i++) if (tool(&x, 98, lab[i], end ? LGRAY : BLUE) && !end) { set += add[i] * 1000L; left = 0; if (set > 99 * 3600000L) set = 0; }
            int sp = e.type == EV_KEY && e.key == XK_space;
            if (button(70, 124, ring ? "Quiet!" : end ? "Pause" : "Start", WHITE, ring || end ? RED : GREEN) || sp) {
                if (ring) { ring = 0; end = left = 0; } else if (end) { left = end - now; end = 0; } else if (set) { end = now + (left ? left : set); left = 0; }
            }
            if (button(150, 124, "Clear", WHITE, DGRAY)) { end = left = set = 0; ring = 0; }
            text(20, 160, "Add up the time, then press Start.", DGRAY, CLEAR);
            text(20, 172, "Keep this window open until it rings.", DGRAY, CLEAR);
        }
        z_present(v);
        if (e.type == EV_CLOSE || (e.type == EV_KEY && e.key == XK_Escape)) return 0;
        if (e.type == EV_DOWN || e.type == EV_KEY) { e.type = EV_TICK; continue; }
        z_next(tab == 3 && run ? 33 : tab == 4 && (end || ring) ? 100 : 1000 - ts.tv_nsec / 1000000, &e);
    }
}
