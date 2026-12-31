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
#include <X11/extensions/scrnsaver.h>

enum { TOP = 13, BOT = 15, MAXTASK = 40 };
static Win *top, *bot;

/* ---------------------------------------------- slow status, read by a helper thread */
enum { NET_NONE, NET_WIFI, NET_WIRE, NET_BUSY };
typedef struct { int vol, mute, net, sig, bat, charging; char ssid[128]; } Info;
static Info st = { .vol = -1, .bat = -1 };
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

static int read_line(const char *dir, const char *name, char *b, int n) {
    char p[320];
    snprintf(p, sizeof p, "/sys/class/power_supply/%s/%s", dir, name);
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    int ok = fgets(b, n, f) != NULL;
    fclose(f);
    b[strcspn(b, "\n")] = 0;
    return ok;
}

/* All batteries of the PC together. A wireless mouse has one too, but that one says that it belongs to a device. */
static void read_battery(Info *s) {
    DIR *d = opendir("/sys/class/power_supply");
    struct dirent *e;
    char b[64];
    int sum = 0, n = 0;
    s->charging = 1;
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.' || !read_line(e->d_name, "type", b, sizeof b) || strcmp(b, "Battery")) continue;
        if (read_line(e->d_name, "scope", b, sizeof b) && !strcmp(b, "Device")) continue;
        if (!read_line(e->d_name, "capacity", b, sizeof b)) continue;
        sum += atoi(b);
        n++;
        if (read_line(e->d_name, "status", b, sizeof b) && !strcmp(b, "Discharging")) s->charging = 0;
    }
    if (d) closedir(d);
    s->bat = n ? sum / n : -1;
}

static void *poller(void *unused) {
    (void)unused;
    Info s = st;
    for (;;) {
        read_sound(&s);
        read_net(&s);
        read_battery(&s);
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

/* ---------------------------------------------- windows */
static Task tasks[MAXTASK], before[MAXTASK];
static int ntasks, desks = 1, desk, slot_x[MAXTASK], slot_w[MAXTASK];
static Window active;

/* A frame that flies from one place to another when a window opens, closes or hides. */
static void zoom(int x0, int y0, int w0, int h0, int x1, int y1, int w1, int h1) {
    static GC g;
    if (!conf_int("animations", 1) || w0 < 1 || w1 < 1) return;
    if (!g) {
        XGCValues v = { .function = GXinvert, .subwindow_mode = IncludeInferiors, .line_width = zscale };
        g = XCreateGC(zd, zroot, GCFunction | GCSubwindowMode | GCLineWidth, &v);
    }
    XGrabServer(zd);
    long began = z_ms();                        /* on slow graphics it skips steps instead of taking longer */
    for (int i = 0; i <= 7 && z_ms() - began < 170; i++) {
        double t = i / 7.0;
        if (z_ms() - began > (i + 1) * 40) continue;
        int x = x0 + (x1 - x0) * t, y = y0 + (y1 - y0) * t, w = w0 + (w1 - w0) * t, h = h0 + (h1 - h0) * t;
        for (int k = 0; k < 2; k++) {
            XDrawRectangle(zd, zroot, g, x, y, w, h);
            XSync(zd, False);
            if (!k) usleep(14000);
        }
    }
    XUngrabServer(zd);
    XFlush(zd);
}

static void scan_tasks(void) {
    static int first = 1;
    int was = ntasks, was_desk = desk;
    memcpy(before, tasks, sizeof(Task) * ntasks);
    active = wm_active();
    desks = wm_number(zroot, "_NET_NUMBER_OF_DESKTOPS", 1);
    desk = wm_number(zroot, "_NET_CURRENT_DESKTOP", 0);
    if (desks > 9) desks = 9;
    ntasks = wm_tasks(tasks, MAXTASK);
    for (int i = 0; i < ntasks; i++) {
        XSelectInput(zd, tasks[i].w, PropertyChangeMask | StructureNotifyMask);
        int k = 0;
        while (k < was && before[k].w != tasks[i].w) k++;
        Task *t = &tasks[i];
        int by = zmy + zmh - BOT * zscale;
        if (first || desk != was_desk || (t->desk != desk && t->desk < 99)) continue;
        if (k == was && t->ww > 1) {                    /* new: from where the mouse is */
            Window a, b;
            int rx, ry, x, y;
            unsigned m;
            XQueryPointer(zd, zroot, &a, &b, &rx, &ry, &x, &y, &m);
            zoom(rx - 20, ry - 14, 40, 28, t->x, t->y, t->ww, t->hh);
        } else if (k < was && before[k].hidden != t->hidden && slot_w[k] > 0) {
            int sx = zmx + slot_x[k] * zscale, sw = slot_w[k] * zscale;
            if (t->hidden) zoom(before[k].x, before[k].y, before[k].ww, before[k].hh, sx, by, sw, BOT * zscale);
            else zoom(sx, by, sw, BOT * zscale, t->x, t->y, t->ww, t->hh);
        }
    }
    for (int k = 0; k < was && !first && desk == was_desk; k++) {   /* closed: shrinks away */
        int i = 0;
        while (i < ntasks && tasks[i].w != before[k].w) i++;
        Task *t = &before[k];
        if (i == ntasks && !t->hidden && t->ww > 1 && (t->desk == desk || t->desk > 99)) zoom(t->x, t->y, t->ww, t->hh, t->x + t->ww / 2 - 10, t->y + t->hh / 2 - 6, 20, 12);
    }
    first = 0;
}

static void go_desk(int d) { if (d >= 0 && d < desks) wm_tell(zroot, "_NET_CURRENT_DESKTOP", d, CurrentTime, 0, 0, 0); }
static void send_to(Window w, int d) { if (w && d >= 0 && d < desks) wm_tell(w, "_NET_WM_DESKTOP", d, 2, 0, 0, 0); }

static void click_task(const Task *t) {
    if (t->w == active && !t->hidden) XIconifyWindow(zd, t->w, DefaultScreen(zd));
    else {
        if (t->desk != desk && t->desk < 99) go_desk(t->desk);
        wm_tell(t->w, "_NET_ACTIVE_WINDOW", 2, CurrentTime, 0, 0, 0);
    }
}

static void full(Window w, int how) { wm_tell(w, "_NET_WM_STATE", how, A("_NET_WM_STATE_MAXIMIZED_VERT"), A("_NET_WM_STATE_MAXIMIZED_HORZ"), 2, 0); }

static void task_menu(const Task *t) {
    static char lab[9][30];
    Item to[10] = { 0 };
    int top_most = wm_has(t->w, "_NET_WM_STATE", "_NET_WM_STATE_ABOVE"), big = wm_has(t->w, "_NET_WM_STATE", "_NET_WM_STATE_MAXIMIZED_VERT");
    Window w = t->w;
    for (int i = 0; i < desks; i++) { snprintf(lab[i], 30, "%s Desktop %d", i == t->desk ? "•" : " ", i + 1); to[i].label = lab[i]; }
    const Item m[] = { { .label = t->hidden ? "Show" : "Hide" }, { .label = big ? "Normal size" : "Full size" }, { .label = top_most ? "Stop keeping on top" : "Keep on top" },
        { .label = "Send to", .sub = to, .off = desks < 2 }, { .label = "-" }, { .label = "Close", .key = "Alt+F4" }, { NULL } };
    int k = popup_here(m);
    if (k == 0) { if (t->hidden) wm_tell(w, "_NET_ACTIVE_WINDOW", 2, CurrentTime, 0, 0, 0); else XIconifyWindow(zd, w, DefaultScreen(zd)); }
    if (k == 1) full(w, !big);
    if (k == 2) wm_tell(w, "_NET_WM_STATE", !top_most, A("_NET_WM_STATE_ABOVE"), 0, 2, 0);
    if (k >= 400) send_to(w, k - 400);
    if (k == 5) wm_tell(w, "_NET_CLOSE_WINDOW", CurrentTime, 2, 0, 0, 0);
}

static void tile(int side) {        /* -1 left half, 1 right half */
    if (!active) return;
    XSizeHints h = { 0 };
    long got;
    XGetWMNormalHints(zd, active, &h, &got);
    if ((h.flags & PMaxSize) && h.max_width == h.min_width) return;
    unsigned long n;
    long *e = wm_prop(active, A("_NET_FRAME_EXTENTS"), XA_CARDINAL, &n), l = 0, r = 0, t = 0, b = 0;
    if (e && n >= 4) { l = e[0]; r = e[1]; t = e[2]; b = e[3]; }
    if (e) XFree(e);
    full(active, 0);
    wm_tell(active, "_NET_MOVERESIZE_WINDOW", NorthWestGravity | 0xF << 8 | 2 << 12,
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

static int conf_12h(void) { static int v; static long t; if (z_ms() > t) { v = conf_int("clock12", 0); t = z_ms() + 3000; } return v; }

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
    static const char *const mini[] = { "....E....", "...EEE...", "..6E7E6..", ".EEE7EEE.", "66667666.", "EEEE7EEEE" };
    for (int j = 0; j < 6; j++) for (int i = 0; i < 9; i++) if (mini[j][i] != '.') pset(8 + i, 3 + j, PIC(mini[j][i] == 'E' ? YELLOW : mini[j][i] == '6' ? BROWN : LGRAY));
    int chg = s.charging, bat = s.bat, low = bat < 0 || chg ? 0 : bat <= 4 ? 2 : bat <= 10;
    static int warned;
    if (low > warned) {
        snprintf(b, sizeof b, "%d%% left. Plug in the charger, or save your work and turn off.", bat);
        notify("Battery almost empty", b, "power");
    }
    warned = low;
    char vol[32];
    if (s.vol < 0) strcpy(vol, "No sound");
    else if (s.mute) strcpy(vol, "Muted");
    else snprintf(vol, sizeof vol, "Vol %d%%", s.vol);
    const char *net = s.net == NET_WIRE ? "Wired" : s.net == NET_BUSY ? "Connecting.." : s.net == NET_WIFI ? "WiFi" : "Offline";

    /* The right side is measured first. If it gets tight, the meters go, then a part of the network's name, the date,
     * the word ZigguratOS and the battery's bar. */
    int wifi = s.net == NET_WIFI, wv = (2 + ulen(vol)) * 8, wn = ulen(net) * 8 + (wifi ? 28 : 0), wb = 0;
    int want = wifi ? ulen(s.ssid) : 0, room = 0, logo = 10, small = 0, x = 0;
    static const char *const clocks[2][3] = { { "%a %m/%d %H:%M:%S", "%m/%d %H:%M", "%H:%M" }, { "%a %m/%d %I:%M:%S %p", "%m/%d %I:%M %p", "%I:%M" } };
    if (want > 20) want = 20;
    for (int need = want ? 8 + 6 * 8 : 0, ok = 0; !ok; need = 0)        /* with at least a part of the name, or else without it */
        for (int i = 0; i < (need ? 3 : 5) && !ok; i++) {
            logo = i < 3 ? 10 : 0;
            small = i == 4 && bat >= 0;
            wb = bat < 0 ? 0 : small ? 24 + 5 * 8 : 24 + 14 * 8;
            x = 22 + logo * 8 + (logo ? 16 : 8);
            strftime(b, sizeof b, clocks[conf_12h()][i > 2 ? 2 : i], localtime(&now));
            room = zlw - x - ulen(b) * 8 - 16 - (8 + wv + 24 + wn + wb);
            ok = room >= need || (!need && i == 4);
        }
    int name = room >= 8 + want * 8 ? want : room >= 8 + 6 * 8 ? room / 8 - 1 : 0, cx = x;
    if (name) { wn += 8 + name * 8; room -= 8 + name * 8; }
    textn(22, 2, "ZigguratOS", logo, RED, CLEAR);
    if (hit(0, 0, x - 8, TOP)) launch("zigui menu");
    x = text(x, 2, b, over(cx, 0, ulen(b) * 8, TOP) ? RED : BLUE, CLEAR) + 16;
    if (hit(cx, 0, x - cx - 12, TOP)) launch("zigui utu");
    int cells = room >= 200 ? 6 : room >= 152 ? 3 : 0;
    if (note_until > z_ms()) textn(x, 2, note, room > 0 ? room / 8 : 0, PURPLE, CLEAR);
    else if (cells) {
        if (hit(x, 0, 80 + cells * 16, TOP)) launch("zigui watch");
        x = text(x, 2, "CPU:", DGRAY, CLEAR);
        bar(x, 2, cells, cpu, GREEN, LGRAY);
        x = text(x + cells * 8 + 16, 2, "Mem:", DGRAY, CLEAR);
        bar(x, 2, cells, mem, PURPLE, LGRAY);
    }

    x = zlw - 8 - wv - 24 - wn - wb;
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
    if (wifi) x = signal_bars(x + 8, 2, s.sig);
    if (name) x = textn(x + 8, 2, s.ssid, name, GREEN, CLEAR);
    if (hit(nx, 0, wn, TOP)) launch("zigui wifi");
    if (hit2(0, 0, zlw, TOP)) {
        static const Item m[] = { { .label = "Clock and calendar" }, { .label = "Sound" }, { .label = "WiFi" }, { .label = "What the PC is doing" }, { .label = "-" }, { .label = "All settings" }, { .label = "Lock the screen", .key = "Win+L" }, { NULL } };
        static const char *const c[] = { "zigui utu", "zigui sound", "zigui wifi", "zigui watch", "", "zigui control", "zigui lock" };
        int k = popup_here(m);
        if (k >= 0) launch(c[k]);
    }
    if (bat >= 0) {
        x += 24;
        if (!small) { x = text(x, 2, "Bat ", BLUE, CLEAR); bar(x, 2, 5, bat, low ? RED : GREEN, LGRAY); x += 40; }
        snprintf(b, sizeof b, "%s%d%%", chg ? "+" : " ", bat);
        text(x, 2, b, low ? RED : DGRAY, CLEAR);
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
    rect(4, 2, 52, 12, hot ? WHITE : HBG);
    text(14, 4, "MENU", hot ? RED : HFG, CLEAR);
    if (hit(0, 0, 58, BOT)) launch("zigui menu");

    int right = zlw - 8;
    if (nlayouts > 1) {
        int g = group() % nlayouts, w = ulen(layouts[g]) * 8 + 8;
        right -= w;
        rect(right, 2, w, 12, over(right, 0, w, BOT) ? HBG : CYAN);
        text(right + 4, 4, layouts[g], over(right, 0, w, BOT) ? HFG : WHITE, CLEAR);
        if (hit(right, 0, w, BOT)) XkbLockGroup(zd, XkbUseCoreKbd, (g + 1) % nlayouts);
        right -= 12;
    }
    for (int i = desks - 1; i >= 0 && desks > 1; i--) {         /* the desktops; the wheel switches too */
        char d[4] = { '1' + i, 0 };
        int used = 0, h;
        right -= 17;
        h = over(right, 0, 17, BOT);
        for (int k = 0; k < ntasks; k++) used |= tasks[k].desk == i;
        rect(right, 2, 16, 12, h ? HBG : i == desk ? WHITE : LBLUE);
        text(right + 4, 4, d, h ? HFG : i == desk ? BLUE : WHITE, CLEAR);
        if (used) rect(right + 3, 12, 10, 1, h ? HFG : i == desk ? RED : WHITE);
        if (hit(right, 0, 17, BOT)) go_desk(i);
    }
    if (e && e->type == EV_WHEEL && over(right, 0, 17 * desks, BOT)) go_desk(desk - e->button);
    right -= 10;
    int here = 0, menu = -1;
    for (int i = 0; i < ntasks; i++) { slot_w[i] = 0; here += tasks[i].desk == desk || tasks[i].desk > 99; }
    int x = 66, room = right - x, w = here ? room / here : 0;
    if (w > 24 * 8) w = 24 * 8;
    for (int i = 0; i < ntasks; i++) {
        if (tasks[i].desk != desk && tasks[i].desk < 100) continue;
        int chars = ulen(tasks[i].title), fit = (w - 22) / 8, on = tasks[i].w == active && !tasks[i].hidden;
        if (fit < 1) break;
        int n = (chars < fit ? chars : fit) * 8 + 16, h = over(x, 0, n, BOT);
        rect(x, 2, n, 12, h ? HBG : on ? WHITE : tasks[i].hidden ? BLUE : LBLUE);
        if (tasks[i].hidden && !h) frame(x, 2, n, 12, LBLUE);
        textn(x + 8, 4, tasks[i].title, fit, h ? HFG : on ? BLUE : WHITE, CLEAR);
        slot_x[i] = x;
        slot_w[i] = n;
        if (hit(x, 0, n, BOT)) click_task(&tasks[i]);
        if (hit2(x, 0, n, BOT)) menu = i;
        if (e && e->type == EV_DOWN && e->button == 2 && h) wm_tell(tasks[i].w, "_NET_CLOSE_WINDOW", CurrentTime, 2, 0, 0, 0);
        x += n + 6;
    }
    ui = NULL;
    z_present(bot);
    if (menu >= 0) task_menu(&tasks[menu]);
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
        case XK_1: case XK_2: case XK_3: case XK_4: case XK_5: case XK_6: case XK_7: case XK_8: case XK_9:
            if (k->state & ShiftMask) send_to(active, s - XK_1); else go_desk(s - XK_1);
            break;
        case XK_l: launch("zigui lock"); break;
        case XK_i: launch("zigui control"); break;
        case XK_m: launch("zigui watch"); break;
        case XK_e: launch("zigui scribe"); break;
        case XK_t: case XK_Return: launch("terminal"); break;
        case XK_w: launch("web"); break;
        case XK_d: wm_tell(zroot, "_NET_SHOWING_DESKTOP", 1, 0, 0, 0, 0); break;
        case XK_Left: tile(-1); break;
        case XK_Right: tile(1); break;
        case XK_Up:
        case XK_Down:
            if (active) full(active, s == XK_Up);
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
        launch("mkdir -p \"$HOME/Pictures\"; scrot \"$HOME/Pictures/Screen-%Y-%m-%d-%H%M%S.png\"; zsound camera");
        say("Picture of the screen saved in Pictures");
        break;
    case XK_Delete: launch("zigui power"); break;
    case XK_Escape: launch("zigui watch"); break;
    case XK_Left: go_desk((desk + desks - 1) % desks); break;
    case XK_Right: go_desk((desk + 1) % desks); break;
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
    grab(XK_Left, ControlMask | Mod1Mask);
    grab(XK_Right, ControlMask | Mod1Mask);
    grab(XK_Escape, ControlMask | ShiftMask);
    int ssb = -1, sse;                  /* the screen server says when nobody touched anything for a while */
    if (XScreenSaverQueryExtension(zd, &ssb, &sse)) XScreenSaverSelectInput(zd, zroot, ScreenSaverNotifyMask);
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
            if (ssb >= 0 && x->type == ssb + ScreenSaverNotify) {
                XScreenSaverNotifyEvent *q = (XScreenSaverNotifyEvent *)x;
                if (q->state == ScreenSaverOn && !(active && wm_has(active, "_NET_WM_STATE", "_NET_WM_STATE_FULLSCREEN"))) launch("zigui saver");
            } else if (x->type == KeyPress || x->type == KeyRelease) key(&x->xkey);
            else if (x->type == PropertyNotify) {
                while (XCheckTypedEvent(zd, PropertyNotify, x)) z_settings(x);
                scan_tasks();
            } else if (x->type == ConfigureNotify && x->xconfigure.window != zroot) {
                Ev next;
                while (XCheckTypedEvent(zd, ConfigureNotify, x)) if (x->xconfigure.window == zroot) return 3;
                if (z_next(120, &next) == EV_TICK) scan_tasks(); else XPutBackEvent(zd, &next.xe);
            } else if (x->type == ConfigureNotify && x->xconfigure.window == zroot
                       && (x->xconfigure.width != rw || x->xconfigure.height != rh)) return 3;  /* screen changed: restart */
        } else if (e.type == EV_DOWN || e.type == EV_WHEEL) {
            if (e.win == top) draw_top(&e);
            else if (e.win == bot) draw_bot(&e);
        }
    }
}
