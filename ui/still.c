/* Everything that takes over the whole screen: screensaver, lock screen, login screen, turning off, and the crash window. */
#include "z16.h"
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pwd.h>
#include <security/pam_appl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <X11/extensions/Xrandr.h>

static Win *cover(void) {                       /* a black window over all monitors, with the main one drawn */
    if (!zd) z_init();
    int scr = DefaultScreen(zd);
    XSetWindowAttributes at = { .override_redirect = True, .background_pixel = 0 };
    Window b = XCreateWindow(zd, zroot, 0, 0, DisplayWidth(zd, scr), DisplayHeight(zd, scr), 0, CopyFromParent, InputOutput, CopyFromParent, CWOverrideRedirect | CWBackPixel, &at);
    XMapRaised(zd, b);
    Win *v = z_open("cover", "ZigguratOS", 0, 0, zlw + 1, zlh + 1, Z_POPUP);
    XMoveWindow(zd, v->id, zmx, zmy);
    XMapRaised(zd, v->id);
    XSync(zd, False);
    z_grab(v);
    return v;
}
static void no_pointer(Win *v) {
    static char none[8];
    XColor c = { 0 };
    Pixmap p = XCreateBitmapFromData(zd, v->id, none, 8, 8);
    XDefineCursor(zd, v->id, XCreatePixmapCursor(zd, p, p, &c, &c, 0, 0));
}

static double rnd(void) { return rand() / (RAND_MAX + 1.0); }

/* A stepped temple, `rows` of its bricks high. */
static void temple(int cx, int base, int rows, int night) {
    enum { TIERS = 6, TH = 12 };
    for (int r = 0; r < rows && r < TIERS * 3; r++) {
        int tier = r / 3, hw = 100 - tier * 15, y = base - (r + 1) * (TH / 3);
        for (int j = 0; j < TH / 3; j++) for (int i = -hw; i < hw; i++) {
            int brick = (i + 200 + (r & 1) * 5) % 10 == 0 || j == TH / 3 - 1;
            pset(cx + i, y + j, PIC(brick ? BLACK : dither(cx + i, y + j, night ? BROWN : YELLOW, night ? BLACK : BROWN, .4 + i / (double)hw * .5)));
        }
        if (r % 3 == 2) rect(cx - hw - 1, y - 1, 2 * hw + 2, 1, PIC(YELLOW));
        int w = 7 + (TIERS * 3 - r) / 3;
        rect(cx - w, y, 2 * w, TH / 3, PIC(LGRAY));
        rect(cx - w, y + 1, 2 * w, 1, PIC(DGRAY));
        rect(cx - w, y + 3, 2 * w, 1, PIC(DGRAY));
    }
    if (rows >= TIERS * 3 + 2) { int t = base - TIERS * TH; rect(cx - 14, t - 15, 28, 15, PIC(BROWN)); rect(cx - 16, t - 17, 32, 2, PIC(YELLOW)); rect(cx - 5, t - 11, 10, 11, PIC(BLACK)); rect(cx - 3, t - 9, 6, 9, PIC(LCYAN)); }
}

/* ------------------------------------------------------------- screensaver */
typedef struct { double x, y, z; int c; } P3;
static int sleeping(Win *v, const char *what, long end) {
    P3 s[260];
    int W = v->w, H = v->h, px = -1, py = -1;
    double lx = W / 3, ly = H / 3, dx = .9, dy = .7;
    int col = 0;
    static const int cols[] = { YELLOW, LRED, LGREEN, LCYAN, LPURPLE, WHITE, LBLUE };
    for (int i = 0; i < 260; i++) s[i] = (P3){ (rnd() - .5) * 400, (rnd() - .5) * 300, rnd() * 200 + 1, i % 7 };
    long began = z_ms();
    Ev e = { .type = EV_TICK };
    for (;;) {
        zg = v;
        if (!strcmp(what, "signs") && z_ms() - began > 60) { for (int k = 0; k < W * H / 7; k++) v->px[rand() % (W * H)] = PIC(BLACK); } else memset(v->px, PIC(BLACK), W * H);
        double t = (z_ms() - began) / 1000.0;
        if (!strcmp(what, "stars")) {
            for (int i = 0; i < 260; i++) {
                s[i].z -= 1.1;
                if (s[i].z < 2) s[i] = (P3){ (rnd() - .5) * 400, (rnd() - .5) * 300, 200, i % 7 };
                int x = W / 2 + s[i].x * 120 / s[i].z, y = H / 2 + s[i].y * 120 / s[i].z, k = s[i].z < 50 ? 2 : 1;
                rect(x, y, k, k, PIC(s[i].z > 140 ? DGRAY : s[i].z > 80 ? LGRAY : i % 9 ? WHITE : YELLOW));
            }
        } else if (!strcmp(what, "logo")) {
            lx += dx; ly += dy;
            if (lx < 0 || lx > W - 96) { dx = -dx; col++; lx = lx < 0 ? 0 : W - 96; }
            if (ly < 0 || ly > H - 82) { dy = -dy; col++; ly = ly < 0 ? 0 : H - 82; }
            icon_big(lx + 16, ly, "logo", 4);
            char c[40];
            time_t now = time(NULL);
            strftime(c, sizeof c, conf_int("clock12", 0) ? "%I:%M %p" : "%H:%M", localtime(&now));
            text(lx + 48 - 40, ly + 66, "ZigguratOS", PIC(cols[col % 7]), CLEAR);
            text(lx + 48 - (int)strlen(c) * 4, ly + 75, c, PIC(LGRAY), CLEAR);
        } else if (!strcmp(what, "signs")) {
            for (int i = 0; i < 120; i++) {
                s[i].y += 1.2 + i % 5 * .5;
                if (s[i].y > H + 10 || t < .1) { s[i].y = t < .1 ? -rnd() * H * 1.5 : -10; s[i].x = (int)(rnd() * W / 10) * 10; }
                int y = (int)s[i].y / 9 * 9;
                wedge(s[i].x + (i % 3) * 2, y, (y / 9 + i) % 3, PIC(YELLOW));
                wedge(s[i].x + (i % 3) * 2, y - 9, (y / 9 + i + 2) % 3, PIC(BROWN));
            }
        }
        z_present(v);
        if (end && z_ms() > end) return 0;
        z_next(!strcmp(what, "none") ? 1000 : 33, &e);
        if (e.type == EV_KEY || e.type == EV_DOWN || e.type == EV_WHEEL) return 1;
        if (e.type == EV_MOVE && e.x >= 0) { if (px >= 0 && abs(e.x - px) + abs(e.y - py) > 3 && z_ms() - began > 700) return 1; if (px < 0) { px = e.x; py = e.y; } }
    }
}

static int lock_screen(Win *v);
int saver_main(int argc, char **argv) {
    srand(time(NULL));
    char *w = argc > 1 ? strdup(argv[1]) : conf_get("saver", "stars");
    Win *v = cover();
    z_single("_ZIGGURAT_SAVER");
    no_pointer(v);
    sleeping(v, w, 0);
    if (conf_int("lock-saver", 0)) { XDefineCursor(zd, v->id, None); return lock_screen(v); }
    return 0;
}

/* ------------------------------------------------------------- lock */
static const char *given;
static int talk(int n, const struct pam_message **m, struct pam_response **r, void *u) {
    (void)u;
    *r = calloc(n, sizeof **r);
    for (int i = 0; i < n; i++) if (m[i]->msg_style == PAM_PROMPT_ECHO_OFF || m[i]->msg_style == PAM_PROMPT_ECHO_ON) (*r)[i].resp = strdup(given);
    return PAM_SUCCESS;
}
static int right(const char *who, const char *pw) {
    pam_handle_t *p = NULL;
    struct pam_conv c = { talk, NULL };
    given = pw;
    if (pam_start("ziggurat", who, &c, &p)) return 0;
    int k = pam_authenticate(p, 0);
    pam_end(p, k);
    return k == PAM_SUCCESS;
}

static void backdrop(Win *v, uint8_t **keep) {
    if (!*keep) { *keep = malloc(v->w * v->h); wall_paint(*keep, v->w, v->h, "night"); }
    memcpy(v->px, *keep, v->w * v->h);
    char b[60];
    time_t now = time(NULL);
    strftime(b, sizeof b, conf_int("clock12", 0) ? "%I:%M" : "%H:%M", localtime(&now));
    int k = v->h > 440 ? 6 : 4;
    for (int d = 2; d >= 0; d -= 2) bigtext(v->w / 2 - (int)strlen(b) * 4 * k + d, v->h / 9 + d, b, PIC(d ? BLACK : WHITE), k);
    strftime(b, sizeof b, "%A, %d %B", localtime(&now));
    text(v->w / 2 - (int)strlen(b) * 4, v->h / 9 + 8 * k + 8, b, PIC(YELLOW), CLEAR);
}

static int lock_screen(Win *v) {
    uint8_t *bg = NULL;
    struct passwd *pw = getpwuid(getuid());
    const char *me = pw ? pw->pw_name : "user";
    int free_ = right(me, ""), bad = 0, dark = 0;       /* without a password there is nothing to type */
    long touched = z_ms();
    Field f;
    field_set(&f, "");
    Ev e = { .type = EV_TICK };
    for (;;) {
        zg = v;
        ui = &e;
        if (z_ms() - touched > 60000 && !dark) { dark = 1; no_pointer(v); sleeping(v, "stars", 0); XDefineCursor(zd, v->id, None); dark = 0; touched = z_ms(); field_set(&f, ""); }
        if (e.type != EV_TICK) touched = z_ms();
        backdrop(v, &bg);
        int w = 240, h = 74, x = v->w / 2 - w / 2, y = v->h * 3 / 5, go = 0;
        rect(x + 4, y + 4, w, h, PIC(BLACK));
        rect(x, y, w, h, WHITE);
        frame(x, y, w, h, PURPLE);
        frame(x + 2, y + 2, w - 4, h - 4, PURPLE);
        icon_big(x + 12, y + 16, "lock", 2);
        textn(x + 54, y + 16, me, 20, RED, CLEAR);
        if (free_) { text(x + 54, y + 34, "Press any key.", BLUE, CLEAR); if (e.type == EV_KEY || e.type == EV_DOWN) return 0; }
        else {
            if (e.type == EV_KEY) { if (e.key == XK_Return) go = 1; else if (e.key == XK_Escape) field_set(&f, ""); else { field_key(&f, &e); bad = 0; } }
            field_draw(&f, x + 54, y + 30, w - 68, 1, 1);
            text(x + 54, y + 50, bad ? "Not right, try again." : "Password, then Enter", bad ? RED : DGRAY, CLEAR);
        }
        z_present(v);
        if (go) {
            text(x + 54, y + 50, "Checking ...         ", PURPLE, WHITE);
            z_present(v);
            if (right(me, f.s)) { memset(f.s, 0, sizeof f.s); return 0; }
            field_set(&f, "");
            bad = 1;
            e.type = EV_TICK;
            continue;
        }
        XRaiseWindow(zd, v->id);
        z_next(1000, &e);
    }
}
int lock_main(int argc, char **argv) {
    (void)argc; (void)argv;
    z_init();
    if (XGetSelectionOwner(zd, A("_ZIGGURAT_LOCK"))) return 0;
    Win *v = cover();
    Atom a = A("_ZIGGURAT_LOCK");               /* a second one must never close the first */
    if (XGetSelectionOwner(zd, a)) return 0;
    XSetSelectionOwner(zd, a, v->id, CurrentTime);
    return lock_screen(v);
}

/* ------------------------------------------------------------- login: talks to greetd */
static int gsock = -1;
static int ask_greetd(const char *json, char *out, int cap) {
    uint32_t n = strlen(json);
    if (write(gsock, &n, 4) != 4 || write(gsock, json, n) != (ssize_t)n) return 0;
    if (read(gsock, &n, 4) != 4 || n >= (uint32_t)cap) return 0;
    uint32_t k = 0;
    while (k < n) { ssize_t r = read(gsock, out + k, n - k); if (r <= 0) return 0; k += r; }
    out[n] = 0;
    return 1;
}
static void js(char *o, const char *s) { for (; *s; s++) { if (*s == '"' || *s == '\\') *o++ = '\\'; if ((unsigned char)*s >= 32) *o++ = *s; } *o = 0; }

static int sign_in(const char *who, const char *pw) {   /* 1 fine, 0 wrong password, -1 other trouble */
    char q[2000], e[1300], r[4096];
    const char *path = getenv("GREETD_SOCK");
    struct sockaddr_un u = { .sun_family = AF_UNIX };
    if (!path) return -1;
    snprintf(u.sun_path, sizeof u.sun_path, "%s", path);
    gsock = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (connect(gsock, (struct sockaddr *)&u, sizeof u)) { close(gsock); return -1; }
    js(e, who);
    snprintf(q, sizeof q, "{\"type\":\"create_session\",\"username\":\"%s\"}", e);
    if (!ask_greetd(q, r, sizeof r)) goto bad;
    for (int i = 0; i < 5 && strstr(r, "\"auth_message\""); i++) {
        int secret = strstr(r, "\"secret\"") || strstr(r, "\"visible\"");
        js(e, pw);
        if (secret) snprintf(q, sizeof q, "{\"type\":\"post_auth_message_response\",\"response\":\"%s\"}", e); else strcpy(q, "{\"type\":\"post_auth_message_response\"}");
        if (!ask_greetd(q, r, sizeof r)) goto bad;
    }
    memset(e, 0, sizeof e);
    if (strstr(r, "\"error\"")) { int k = strstr(r, "auth_error") ? 0 : -1; ask_greetd("{\"type\":\"cancel_session\"}", r, sizeof r); close(gsock); return k; }
    if (!ask_greetd("{\"type\":\"start_session\",\"cmd\":[\"/usr/local/bin/ziggurat-start\"],\"env\":[]}", r, sizeof r) || strstr(r, "\"error\"")) goto bad;
    return 1;
bad:
    close(gsock);
    return -1;
}

int login_main(int argc, char **argv) {
    (void)argc; (void)argv;
    Win *v = cover();
    uint8_t *bg = NULL;
    char name[8][60];
    int n = 0, sel = -1, bad = 0;
    struct passwd *p;
    while ((p = getpwent()) && n < 8) if (p->pw_uid >= 1000 && p->pw_uid < 60000) snprintf(name[n++], 60, "%s", p->pw_name);
    endpwent();
    if (n == 1) sel = 0;
    Field f;
    field_set(&f, "");
    Ev e = { .type = EV_TICK };
    for (;;) {
        int go = 0, act = 0;
        zg = v;
        ui = &e;
        backdrop(v, &bg);
        int w = 264, h = sel >= 0 ? 90 : 34 + n * 22, x = v->w / 2 - w / 2, y = v->h * 11 / 20;
        rect(x + 4, y + 4, w, h, PIC(BLACK));
        rect(x, y, w, h, WHITE);
        frame(x, y, w, h, PURPLE);
        frame(x + 2, y + 2, w - 4, h - 4, PURPLE);
        if (sel < 0) {
            text(x + 12, y + 10, "Who are you?", PURPLE, CLEAR);
            static int at;
            if (e.type == EV_KEY) { if (e.key == XK_Down) at = (at + 1) % n; if (e.key == XK_Up) at = (at + n - 1) % n; if (e.key == XK_Return) { sel = at; e.type = EV_TICK; field_set(&f, ""); bad = 0; continue; } }
            for (int i = 0; i < n; i++) {
                int yy = y + 24 + i * 22;
                if (e.type == EV_MOVE && over(x + 6, yy, w - 12, 21)) at = i;
                if (i == at) rect(x + 6, yy, w - 12, 21, HBG);
                icon(x + 12, yy + 2, "user");
                text(x + 36, yy + 7, name[i], i == at ? HFG : BLUE, CLEAR);
                if (hit(x + 6, yy, w - 12, 21)) { sel = i; field_set(&f, ""); bad = 0; go = 2; }
            }
            if (go) { e.type = EV_TICK; continue; }
        } else {
            icon_big(x + 14, y + 14, "user", 2);
            text(x + 58, y + 14, name[sel], RED, CLEAR);
            if (e.type == EV_KEY) { if (e.key == XK_Return) go = 1; else if (e.key == XK_Escape && n > 1) { sel = -1; e.type = EV_TICK; continue; } else { field_key(&f, &e); bad = 0; } }
            field_draw(&f, x + 58, y + 26, w - 72, 1, 1);
            text(x + 58, y + 46, bad == 1 ? "Not right, try again." : bad ? "That didn't work." : "Password, then Enter", bad ? RED : DGRAY, CLEAR);
            if (button(x + 58, y + 64, "Come in", WHITE, GREEN)) go = 1;
            if (n > 1 && button(x + 130, y + 64, "Somebody else", WHITE, DGRAY)) { sel = -1; e.type = EV_TICK; continue; }
        }
        for (int i = 0; i < 2; i++) { int bx = v->w - 30 - i * 26, by = v->h - 28; icon(bx, by, i ? "restart" : "power"); if (hit(bx - 3, by - 3, 22, 22)) act = i + 1; }
        z_present(v);
        if (act) { launch(act == 1 ? "systemctl poweroff" : "systemctl reboot"); }
        if (go == 1) {
            text(x + 58, y + 46, "One moment ...        ", PURPLE, WHITE);
            z_present(v);
            int k = sign_in(name[sel], f.s);
            memset(f.s, 0, sizeof f.s);
            if (k == 1) { memset(v->px, PIC(BLACK), v->w * v->h); z_present(v); return 0; }
            field_set(&f, "");
            bad = k == 0 ? 1 : 2;
            e.type = EV_TICK;
            continue;
        }
        z_next(1000, &e);
    }
}

/* ------------------------------------------------------------- turning off */
int bye_main(int argc, char **argv) {
    int again = argc > 1 && !strcmp(argv[1], "restart"), leave = argc > 1 && !strcmp(argv[1], "leave");
    srand(4);
    Win *v = cover();
    z_single("_ZIGGURAT_BYE");
    no_pointer(v);
    play_sound("stop");
    int cx = v->w / 2, base = v->h / 2 + 60;
    static struct { double x, y, dx, dy; } b[160];
    for (int i = 0; i < 160; i++) { b[i].x = cx + (rnd() - .5) * 180; b[i].y = -1; }
    for (int f = 0; f < 46; f++) {              /* the temple is taken down again, row by row */
        zg = v;
        int rows = 20 - f / 2;
        for (int y = 0; y < v->h; y++) for (int x = 0; x < v->w; x++) pset(x, y, PIC(dither(x, y, BLACK, f < 20 ? PURPLE : BLUE, y > base ? 0 : (.55 - f * .012) * y / base)));
        for (int i = 0; i < 70; i++) if (i < 10 + f * 2) pset(i * 97 % v->w, i * 53 % (base - 40), PIC(i % 4 ? LGRAY : WHITE));
        rect(0, base, v->w, 1, PIC(BROWN));
        temple(cx, base, rows, 1);
        for (int i = 0; i < f * 3 && i < 160; i++) {
            if (b[i].y < 0) { b[i].y = base - rows * 4; b[i].dx = (rnd() - .5) * 6; b[i].dy = -rnd() * 3; }
            b[i].x += b[i].dx; b[i].y += b[i].dy; b[i].dy += .5;
            if (b[i].y < base) rect(b[i].x, b[i].y, 4, 3, PIC(i & 1 ? BROWN : YELLOW));
        }
        const char *s = again ? "The temple is built again in a moment." : leave ? "See you soon." : "The gates close. Good night.";
        text(cx - ulen(s) * 4, base + 30, s, PIC(YELLOW), CLEAR);
        z_present(v);
        usleep(33000);
    }
    memset(v->px, PIC(BLACK), v->w * v->h);
    z_present(v);
    usleep(250000);
    XSync(zd, False);
    if (leave) { launch("pkill -u $(id -u) -x xinit || pkill -u $(id -u) Xorg"); sleep(3); return 0; }
    if (getenv("ZIG_BYE_TEST")) return 0;
    const char *a[] = { "systemctl", again ? "reboot" : "poweroff", NULL };
    char o[300];
    if (run_wait(a, o, sizeof o)) return 1;
    sleep(30);                                  /* stay black until the PC is off */
    return 0;
}

/* ------------------------------------------------------------- something crashed */
int oops_main(int argc, char **argv) {          /* zigui oops <program> <signal> [command to start it again] */
    enum { W = 372, H = 148 };
    const char *what = argc > 1 ? argv[1] : "A program", *cmd = argc > 3 && argv[3][0] ? argv[3] : NULL;
    int sig = argc > 2 ? atoi(argv[2]) : 0;
    static const struct { int s; const char *t; } why[] = { { 11, "It used memory that isn't its own." }, { 6, "It found a mistake in itself." }, { 8, "It tried to divide by zero." }, { 7, "It couldn't read its memory." }, { 4, "It ran into broken code." } };
    const char *w = "It stopped without saying why.";
    for (int i = 0; i < 5; i++) if (why[i].s == sig) w = why[i].t;
    z_init();
    Win *v = z_open("oops", "A tablet broke", (zlw - W) / 2, (zlh - H) / 2 - 10, W, H, Z_FIXED | Z_DIALOG);
    z_icon(v, "fire");
    XMapRaised(zd, v->id);
    play_sound("error");
    Ev e = { .type = EV_TICK };
    for (;;) {
        zg = v;
        ui = &e;
        rect(0, 0, W, H, PIC(RED));
        for (int y = 0; y < H; y++) for (int x = 0; x < 78; x++) pset(x, y, PIC(dither(x, y, BLACK, BROWN, .35)));
        /* a clay tablet with a crack */
        for (int y = 0; y < 84; y++) for (int x = 0; x < 54; x++) if (!((x < 3 || x > 50) && (y < 3 || y > 80))) pset(12 + x + (y > 40 + x / 6 ? 3 : 0), 16 + y + (y > 40 + x / 6 ? 5 : 0), PIC(dither(x, y, YELLOW, BROWN, .3 + y / 200.0)));
        for (int i = 0; i < 6; i++) wedges(17 + (i > 2 ? 3 : 0), 23 + i * 12 + (i > 2 ? 6 : 0), 46, PIC(RED), i + 3);
        for (int x = 0; x < 58; x++) rect(12 + x, 56 + x / 6 + (x * 7 % 5), 1, 5, PIC(BLACK));
        bigtext(88, 14, "Oh no!", PIC(YELLOW), 2);
        char b[200];
        snprintf(b, sizeof b, "%.24s stopped working.", what);
        text(88, 40, b, PIC(WHITE), CLEAR);
        text(88, 54, w, PIC(WHITE), CLEAR);
        text(88, 72, "The rest of the system is fine.", PIC(YELLOW), CLEAR);
        if (sig) textf(88, 86, PIC(LRED), "Sign %d. More in Watchtower, Logs.", sig);
        int x = 88;
        if (cmd && tool(&x, H - 26, "Open it again", GREEN)) { launch(cmd); return 0; }
        if (tool(&x, H - 26, "Logs", BLUE)) { launch("zigui watch 2"); return 0; }
        if (tool(&x, H - 26, "Close", DGRAY)) return 0;
        z_present(v);
        if (e.type == EV_CLOSE || (e.type == EV_KEY && (e.key == XK_Escape || e.key == XK_Return))) return 0;
        z_next(1000, &e);
    }
}
