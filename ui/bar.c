/* The status line on top, the task bar at the bottom, and the global keys. */
#include "z16.h"
#include <ctype.h>
#include <dirent.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/XF86keysym.h>
#include <X11/XKBlib.h>

enum { TOP = 13, BOT = 15, MAXTASK = 40 };
static Win *top, *bot;

/* ---------------------------------------------- slow status, read by a helper thread */
enum { NET_NONE, NET_WIFI, NET_WIRE, NET_BUSY };
typedef struct { int vol, mute, net, sig; char ssid[128]; } Info;
static Info st = { .vol = -1 };
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static int nudged;

static void unescape(char *s) {
    char *o = s;
    for (; *s; s++) { if (*s == '\\' && s[1]) s++; *o++ = *s; }
    *o = 0;
}

static void read_sound(Info *s) {
    static char o[4096];
    const char *vol[] = { "pactl", "get-sink-volume", "@DEFAULT_SINK@", NULL };
    const char *mute[] = { "pactl", "get-sink-mute", "@DEFAULT_SINK@", NULL };
    s->vol = -1;
    if (!run_wait(vol, o, sizeof o)) {
        char *p = strchr(o, '%');
        while (p && p > o && isdigit((unsigned char)p[-1])) p--;
        if (p) s->vol = atoi(p);
    }
    s->mute = !run_wait(mute, o, sizeof o) && strstr(o, "yes");
}

static void read_net(Info *s) {
    static char o[16384];
    const char *dev[] = { "nmcli", "-t", "-f", "TYPE,STATE,CONNECTION", "dev", NULL };
    const char *sig[] = { "nmcli", "-t", "-f", "IN-USE,SIGNAL", "dev", "wifi", "list", "--rescan", "no", NULL };
    int net = NET_NONE;
    s->ssid[0] = 0;
    if (!run_wait(dev, o, sizeof o))
        for (char *l = strtok(o, "\n"); l; l = strtok(NULL, "\n")) {
            char *state = strchr(l, ':'), *name = state ? strchr(state + 1, ':') : NULL;
            if (!name) continue;
            *state++ = 0;
            *name++ = 0;
            int wifi = !strcmp(l, "wifi"), wire = !strcmp(l, "ethernet");
            if (!wifi && !wire) continue;
            if (!strcmp(state, "connected")) {
                if (wire) net = NET_WIRE;
                else if (net != NET_WIRE) { net = NET_WIFI; unescape(name); snprintf(s->ssid, sizeof s->ssid, "%s", name); }
            } else if (!strncmp(state, "connecting", 10) && net == NET_NONE) net = NET_BUSY;
        }
    if (net == NET_WIFI && !run_wait(sig, o, sizeof o)) {
        char *p = strstr(o, "*:");
        if (p) s->sig = atoi(p + 2);
    }
    s->net = net;
}

static void *poller(void *unused) {
    (void)unused;
    Info s = st;
    for (;;) {
        read_sound(&s);
        read_net(&s);
        pthread_mutex_lock(&mu);
        st = s;
        if (!nudged) {
            struct timespec t;
            clock_gettime(CLOCK_REALTIME, &t);
            t.tv_sec += 2;
            pthread_cond_timedwait(&cv, &mu, &t);
        }
        nudged = 0;
        pthread_mutex_unlock(&mu);
    }
    return NULL;
}

static void nudge(void) {
    pthread_mutex_lock(&mu);
    nudged = 1;
    pthread_cond_signal(&cv);
    pthread_mutex_unlock(&mu);
}

/* ---------------------------------------------- quick status */
static int cpu_pct(void) {
    static unsigned long long pt, pi;
    unsigned long long v[8] = { 0 }, t = 0;
    FILE *f = fopen("/proc/stat", "r");
    if (!f) return 0;
    if (fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7)) {}
    fclose(f);
    for (int i = 0; i < 8; i++) t += v[i];
    unsigned long long idle = v[3] + v[4], dt = t - pt, di = idle - pi;
    pt = t;
    pi = idle;
    return dt ? (int)(100 - 100 * di / dt) : 0;
}

static int mem_pct(void) {
    long total = 1, avail = 0, v;
    char k[64];
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) return 0;
    while (fscanf(f, "%63s %ld kB\n", k, &v) == 2) {
        if (!strcmp(k, "MemTotal:")) total = v;
        if (!strcmp(k, "MemAvailable:")) { avail = v; break; }
    }
    fclose(f);
    return (int)(100 - 100 * avail / total);
}

static int read_line(const char *dir, const char *name, char *b, int n) {
    char p[300];
    snprintf(p, sizeof p, "/sys/class/power_supply/%s/%s", dir, name);
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    int ok = fgets(b, n, f) != NULL;
    fclose(f);
    b[strcspn(b, "\n")] = 0;
    return ok;
}

static int battery(int *charging) {
    DIR *d = opendir("/sys/class/power_supply");
    struct dirent *e;
    int pct = -1;
    char b[64];
    while (d && (e = readdir(d)))
        if (!strncmp(e->d_name, "BAT", 3) && read_line(e->d_name, "capacity", b, sizeof b)) {
            pct = atoi(b);
            *charging = read_line(e->d_name, "status", b, sizeof b) && strcmp(b, "Discharging");
            break;
        }
    if (d) closedir(d);
    return pct;
}

/* ---------------------------------------------- windows (EWMH) */
typedef struct { Window w; char title[200]; } Task;
static Task tasks[MAXTASK];
static int ntasks;
static Window active;

static Atom A(const char *n) { return XInternAtom(zd, n, False); }

static void *prop(Window w, Atom a, Atom type, unsigned long *n) {
    Atom rt;
    int rf;
    unsigned long left;
    unsigned char *d = NULL;
    *n = 0;
    if (XGetWindowProperty(zd, w, a, 0, 2048, False, type, &rt, &rf, n, &left, &d) != Success) return NULL;
    if (!*n && d) { XFree(d); d = NULL; }
    return d;
}

static int has_atom(Window w, const char *p, const char *v) {
    unsigned long n;
    Atom *a = prop(w, A(p), XA_ATOM, &n), want = A(v);
    int yes = 0;
    for (unsigned long i = 0; a && i < n; i++) yes |= a[i] == want;
    if (a) XFree(a);
    return yes;
}

static void tell_wm(Window w, const char *type, long a, long b, long c, long d, long e) {
    XEvent x = { 0 };
    x.xclient.type = ClientMessage;
    x.xclient.window = w;
    x.xclient.message_type = A(type);
    x.xclient.format = 32;
    long v[5] = { a, b, c, d, e };
    memcpy(x.xclient.data.l, v, sizeof v);
    XSendEvent(zd, zroot, False, SubstructureRedirectMask | SubstructureNotifyMask, &x);
}

static void scan_tasks(void) {
    unsigned long n, m;
    Window *w = prop(zroot, A("_NET_ACTIVE_WINDOW"), XA_WINDOW, &n);
    active = w ? w[0] : 0;
    if (w) XFree(w);
    w = prop(zroot, A("_NET_CLIENT_LIST"), XA_WINDOW, &n);
    ntasks = 0;
    for (unsigned long i = 0; w && i < n && ntasks < MAXTASK; i++) {
        if (has_atom(w[i], "_NET_WM_STATE", "_NET_WM_STATE_SKIP_TASKBAR")
            || has_atom(w[i], "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_DOCK")) continue;
        XSelectInput(zd, w[i], PropertyChangeMask);
        Task *t = &tasks[ntasks++];
        t->w = w[i];
        char *s = prop(w[i], A("_NET_WM_NAME"), A("UTF8_STRING"), &m);
        if (!s) s = prop(w[i], XA_WM_NAME, XA_STRING, &m);
        snprintf(t->title, sizeof t->title, "%s", s ? s : "Window");
        if (s) XFree(s);
    }
    if (w) XFree(w);
}

static void click_task(Window w) {
    if (w == active) XIconifyWindow(zd, w, DefaultScreen(zd));
    else tell_wm(w, "_NET_ACTIVE_WINDOW", 2, CurrentTime, 0, 0, 0);
}

static void tile(int side) {        /* -1 left half, 1 right half */
    if (!active) return;
    XSizeHints h = { 0 };
    long got;
    XGetWMNormalHints(zd, active, &h, &got);
    if ((h.flags & PMaxSize) && h.max_width == h.min_width) return;
    unsigned long n;
    long *e = prop(active, A("_NET_FRAME_EXTENTS"), XA_CARDINAL, &n), l = 0, r = 0, t = 0, b = 0;
    if (e && n >= 4) { l = e[0]; r = e[1]; t = e[2]; b = e[3]; }
    if (e) XFree(e);
    tell_wm(active, "_NET_WM_STATE", 0, A("_NET_WM_STATE_MAXIMIZED_VERT"), A("_NET_WM_STATE_MAXIMIZED_HORZ"), 2, 0);
    tell_wm(active, "_NET_MOVERESIZE_WINDOW", NorthWestGravity | 0xF << 8 | 2 << 12,
            zmx + (side > 0 ? zmw / 2 : 0), zmy + TOP * zscale, zmw / 2 - l - r, zmh - (TOP + BOT) * zscale - t - b);
}

/* ---------------------------------------------- keyboard layouts */
static char layouts[4][8];
static int nlayouts, xkb_base;

static void read_layouts(void) {
    char b[64] = "", p[400];
    const char *home = getenv("HOME");
    snprintf(p, sizeof p, "%s/.config/keyboards", home ? home : "");
    FILE *f = fopen(p, "r");
    if (!f) f = fopen("/etc/ziggurat-keyboards", "r");
    if (f) { if (!fgets(b, sizeof b, f)) b[0] = 0; fclose(f); }
    if (!b[0]) strcpy(b, "us");
    for (char *t = strtok(b, ",\n"); t && nlayouts < 4; t = strtok(NULL, ",\n")) {
        const char *n = !strcmp(t, "us") || !strcmp(t, "gb") ? "EN" : !strcmp(t, "il") ? "HE" : t;
        snprintf(layouts[nlayouts], 8, "%s", n);
        for (char *c = layouts[nlayouts]; *c; c++) *c = toupper((unsigned char)*c);
        nlayouts++;
    }
}

static int group(void) {
    XkbStateRec s = { 0 };
    XkbGetState(zd, XkbUseCoreKbd, &s);
    return s.group;
}

/* ---------------------------------------------- drawing */
static char note[80];
static long note_until;

static void say(const char *s) {
    snprintf(note, sizeof note, "%s", s);
    note_until = z_ms() + 3500;
}

static int signal_bars(int x, int y, int pct) {
    int lit = pct >= 75 ? 4 : pct >= 50 ? 3 : pct >= 25 ? 2 : 1;
    for (int i = 0; i < 4; i++) rect(x + i * 5, y + 6 - i * 2, 4, 2 + i * 2, i < lit ? GREEN : LGRAY);
    return x + 20;
}

static void draw_top(Ev *e) {
    static int cpu, mem;
    static time_t last;
    zg = top;
    ui = e;
    time_t now = time(NULL);
    if (now != last) { cpu = cpu_pct(); mem = mem_pct(); last = now; }
    Info s;
    pthread_mutex_lock(&mu);
    s = st;
    pthread_mutex_unlock(&mu);

    rect(0, 0, zlw, TOP, WHITE);
    rect(0, TOP - 1, zlw, 1, BLUE);
    char b[160];
    int x = text(8, 2, "ZigguratOS", RED, CLEAR) + 16;
    if (hit(0, 0, x - 8, TOP)) launch("zigui menu");
    strftime(b, sizeof b, "%a %m/%d %H:%M:%S", localtime(&now));
    x = text(x, 2, b, BLUE, CLEAR) + 16;
    if (note_until > z_ms()) text(x, 2, note, PURPLE, CLEAR);
    else if (zlw >= 640) {
        x = text(x, 2, "CPU:", DGRAY, CLEAR);
        bar(x, 2, 6, cpu, GREEN, LGRAY);
        x = text(x + 48 + 16, 2, "Mem:", DGRAY, CLEAR);
        bar(x, 2, 6, mem, PURPLE, LGRAY);
    }

    int chg = 0, bat = battery(&chg);
    char vol[32], net[64];
    if (s.vol < 0) strcpy(vol, "No sound");
    else if (s.mute) strcpy(vol, "Muted");
    else snprintf(vol, sizeof vol, "Vol %d%%", s.vol);
    int nl = ulen(s.ssid);
    snprintf(net, sizeof net, "%s", s.net == NET_WIRE ? "Wired" : s.net == NET_BUSY ? "Connecting.." : s.net == NET_WIFI ? "WiFi" : "Offline");
    int wv = (2 + ulen(vol)) * 8, wn = ulen(net) * 8 + (s.net == NET_WIFI ? 8 + 20 + 8 + (nl > 20 ? 20 : nl) * 8 : 0);
    int wb = bat >= 0 ? 4 * 8 + 5 * 8 + 5 * 8 : 0;
    x = zlw - 8 - wv - 24 - wn - (wb ? wb + 24 : 0);
    int vx = x;
    text(x, 2, "♪", PURPLE, CLEAR);
    text(x + 16, 2, vol, over(vx, 0, wv, TOP) ? RED : s.mute || s.vol < 0 ? LRED : BLUE, CLEAR);
    if (hit(vx, 0, wv, TOP)) launch("zigui sound");
    if (e && e->type == EV_WHEEL && over(vx - 8, 0, wv + 16, TOP)) {
        const char *up[] = { "wpctl", "set-volume", "-l", "1.0", "@DEFAULT_AUDIO_SINK@", e->button > 0 ? "5%+" : "5%-", NULL };
        run_wait(up, b, sizeof b);
        nudge();
    }
    x += wv + 24;
    int nx = x;
    x = text(x, 2, net, over(nx, 0, wn, TOP) ? RED : s.net == NET_NONE ? LRED : s.net == NET_WIRE ? GREEN : BLUE, CLEAR);
    if (s.net == NET_WIFI) {
        x = signal_bars(x + 8, 2, s.sig) + 8;
        x = textn(x, 2, s.ssid, 20, GREEN, CLEAR);
    }
    if (hit(nx, 0, wn, TOP)) launch("zigui wifi");
    if (bat >= 0) {
        x = text(x + 24, 2, "Bat ", BLUE, CLEAR);
        bar(x, 2, 5, bat, bat < 15 && !chg ? RED : GREEN, LGRAY);
        snprintf(b, sizeof b, "%s%d%%", chg ? "+" : " ", bat);
        text(x + 40, 2, b, DGRAY, CLEAR);
    }
    ui = NULL;
    z_present(top);
}

static void draw_bot(Ev *e) {
    zg = bot;
    ui = e;
    rect(0, 0, zlw, BOT, BLUE);
    rect(0, 0, zlw, 1, WHITE);
    int hot = over(0, 0, 58, BOT);
    rect(4, 2, 52, 12, hot ? WHITE : YELLOW);
    text(14, 4, "MENU", RED, CLEAR);
    if (hit(0, 0, 58, BOT)) launch("zigui menu");

    int right = zlw - 8;
    if (nlayouts > 1) {
        int g = group() % nlayouts, w = ulen(layouts[g]) * 8 + 8;
        right -= w;
        rect(right, 2, w, 12, over(right, 0, w, BOT) ? YELLOW : CYAN);
        text(right + 4, 4, layouts[g], over(right, 0, w, BOT) ? RED : WHITE, CLEAR);
        if (hit(right, 0, w, BOT)) XkbLockGroup(zd, XkbUseCoreKbd, (g + 1) % nlayouts);
        right -= 12;
    }
    int x = 66, room = right - x, w = ntasks ? room / ntasks : 0;
    if (w > 24 * 8) w = 24 * 8;
    for (int i = 0; i < ntasks; i++) {
        int chars = ulen(tasks[i].title), fit = (w - 22) / 8, on = tasks[i].w == active;
        if (fit < 1) break;
        int n = (chars < fit ? chars : fit) * 8 + 16, h = over(x, 0, n, BOT);
        rect(x, 2, n, 12, h ? YELLOW : on ? WHITE : LBLUE);
        textn(x + 8, 4, tasks[i].title, fit, h ? RED : on ? BLUE : WHITE, CLEAR);
        if (hit(x, 0, n, BOT)) click_task(tasks[i].w);
        if (e && e->type == EV_DOWN && e->button == 2 && h) tell_wm(tasks[i].w, "_NET_CLOSE_WINDOW", CurrentTime, 2, 0, 0, 0);
        x += n + 6;
    }
    const char *tip = "Win: menu  Alt+Tab: switch";
    if (right - x > ulen(tip) * 8 + 8) text(right - ulen(tip) * 8, 4, tip, LCYAN, CLEAR);
    ui = NULL;
    z_present(bot);
}

/* ---------------------------------------------- global keys */
static void grab(KeySym k, unsigned mod) {
    KeyCode c = XKeysymToKeycode(zd, k);
    unsigned lock[] = { 0, LockMask, Mod2Mask, LockMask | Mod2Mask };
    for (int i = 0; c && i < 4; i++) XGrabKey(zd, c, mod | lock[i], zroot, False, GrabModeAsync, GrabModeAsync);
}

static void run_say(const char *cmd) { launch(cmd); nudge(); }

static void key(XKeyEvent *k) {
    static int down, used;
    unsigned m;
    KeySym s;
    XkbLookupKeySym(zd, k->keycode, k->state & (LockMask | Mod2Mask), &m, &s);
    int press = k->type == KeyPress;
    if (s == XK_Super_L || s == XK_Super_R) {
        if (press) { down = 1; used = 0; }
        else { if (down && !used) launch("zigui menu"); down = 0; }
        return;
    }
    if (!press) return;
    if (down || (k->state & Mod4Mask)) {
        used = 1;
        switch (s) {
        case XK_space: launch("zigui menu"); break;
        case XK_e: launch("files"); break;
        case XK_t: case XK_Return: launch("terminal"); break;
        case XK_w: launch("web"); break;
        case XK_d: tell_wm(zroot, "_NET_SHOWING_DESKTOP", 1, 0, 0, 0, 0); break;
        case XK_Left: tile(-1); break;
        case XK_Right: tile(1); break;
        case XK_Up:
        case XK_Down:
            if (active) tell_wm(active, "_NET_WM_STATE", s == XK_Up, A("_NET_WM_STATE_MAXIMIZED_VERT"),
                                A("_NET_WM_STATE_MAXIMIZED_HORZ"), 2, 0);
            break;
        }
        return;
    }
    switch (s) {
    case XF86XK_AudioRaiseVolume: run_say("wpctl set-mute @DEFAULT_AUDIO_SINK@ 0; wpctl set-volume -l 1.0 @DEFAULT_AUDIO_SINK@ 5%+"); break;
    case XF86XK_AudioLowerVolume: run_say("wpctl set-volume @DEFAULT_AUDIO_SINK@ 5%-"); break;
    case XF86XK_AudioMute: run_say("wpctl set-mute @DEFAULT_AUDIO_SINK@ toggle"); break;
    case XF86XK_AudioMicMute: run_say("wpctl set-mute @DEFAULT_AUDIO_SOURCE@ toggle"); break;
    case XF86XK_MonBrightnessUp: launch("brightnessctl -q set 5%+"); break;
    case XF86XK_MonBrightnessDown: launch("brightnessctl -q -n set 5%-"); break;
    case XK_Print:
        launch("mkdir -p \"$HOME/Pictures\"; scrot \"$HOME/Pictures/Screen-%Y-%m-%d-%H%M%S.png\"");
        say("Picture of the screen saved in Pictures");
        break;
    case XK_Delete: launch("zigui power"); break;
    case XK_t: launch("terminal"); break;
    }
}

static Win *dock(int y, int h, int at_top) {
    Win *w = z_open("bar", at_top ? "Status line" : "Task bar", 0, y, zlw, h, Z_DOCK | Z_FIXED);
    XMoveResizeWindow(zd, w->id, zmx, at_top ? zmy : zmy + zmh - h * zscale, zmw, h * zscale);
    long rh = DisplayHeight(zd, DefaultScreen(zd)), s[12] = { 0 };
    if (at_top) { s[2] = zmy + h * zscale; s[8] = zmx; s[9] = zmx + zmw - 1; }
    else { s[3] = rh - zmy - zmh + h * zscale; s[10] = zmx; s[11] = zmx + zmw - 1; }
    XChangeProperty(zd, w->id, A("_NET_WM_STRUT_PARTIAL"), XA_CARDINAL, 32, PropModeReplace, (unsigned char *)s, 12);
    XChangeProperty(zd, w->id, A("_NET_WM_STRUT"), XA_CARDINAL, 32, PropModeReplace, (unsigned char *)s, 4);
    long all = 0xFFFFFFFF;
    XChangeProperty(zd, w->id, A("_NET_WM_DESKTOP"), XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&all, 1);
    XMapWindow(zd, w->id);
    return w;
}

int bar_main(int argc, char **argv) {
    (void)argc; (void)argv;
    z_init();
    if (zmw % zscale) zlw++;        /* cover the last odd pixel column too */
    read_layouts();
    top = dock(0, TOP, 1);
    bot = dock(zlh - BOT, BOT, 0);
    XSelectInput(zd, zroot, PropertyChangeMask | StructureNotifyMask);
    int op, err, maj = 1, min = 0;
    XkbQueryExtension(zd, &op, &xkb_base, &err, &maj, &min);
    XkbSelectEventDetails(zd, XkbUseCoreKbd, XkbStateNotify, XkbGroupStateMask, XkbGroupStateMask);
    grab(XK_Super_L, 0);
    grab(XK_Super_R, 0);
    KeySym media[] = { XF86XK_AudioRaiseVolume, XF86XK_AudioLowerVolume, XF86XK_AudioMute, XF86XK_AudioMicMute,
                       XF86XK_MonBrightnessUp, XF86XK_MonBrightnessDown, XK_Print };
    for (unsigned i = 0; i < sizeof media / sizeof *media; i++) grab(media[i], 0);
    grab(XK_Delete, ControlMask | Mod1Mask);
    grab(XK_t, ControlMask | Mod1Mask);
    pthread_t t;
    pthread_create(&t, NULL, poller, NULL);
    scan_tasks();
    int rw = DisplayWidth(zd, DefaultScreen(zd)), rh = DisplayHeight(zd, DefaultScreen(zd));
    for (;;) {
        Ev e;
        draw_top(NULL);
        draw_bot(NULL);
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        z_next(1001 - ts.tv_nsec / 1000000, &e);
        if (e.type == EV_TICK) scan_tasks();
        else if (e.type == EV_OTHER) {
            XEvent *x = &e.xe;
            if (x->type == KeyPress || x->type == KeyRelease) key(&x->xkey);
            else if (x->type == PropertyNotify) {
                while (XCheckTypedEvent(zd, PropertyNotify, x)) {}
                scan_tasks();
            } else if (x->type == ConfigureNotify && x->xconfigure.window == zroot
                       && (x->xconfigure.width != rw || x->xconfigure.height != rh)) return 3;  /* screen changed: restart */
        } else if (e.type == EV_DOWN || e.type == EV_WHEEL) {
            if (e.win == top) draw_top(&e);
            else if (e.win == bot) draw_bot(&e);
        }
    }
}
