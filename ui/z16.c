#include "z16.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <X11/Xatom.h>
#include <X11/XKBlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xrandr.h>
#include <X11/extensions/shape.h>
#include "font.h"
#include "icons.h"

static const uint32_t pal[16] = {
    0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
    0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF };

Display *zd;
Window zroot;
int zscale = 2, zmx, zmy, zmw, zmh, zlw, zlh;
Win *zg;
Ev *ui;
int ui_mx = -1, ui_my = -1;

static Win *wins[8];
static int nwins;
static GC gc;
static Atom a_proto, a_delete, a_name, a_utf8;

static int quiet_errors(Display *d, XErrorEvent *e) { (void)d; (void)e; return 0; }

long z_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

void z_init(void) {
    zd = XOpenDisplay(NULL);
    if (!zd) { fprintf(stderr, "no screen to draw on (is the desktop running?)\n"); exit(1); }
    fcntl(ConnectionNumber(zd), F_SETFD, FD_CLOEXEC);
    signal(SIGCHLD, SIG_DFL);
    XSetErrorHandler(quiet_errors);
    zroot = DefaultRootWindow(zd);
    int scr = DefaultScreen(zd), n = 0;
    zmw = DisplayWidth(zd, scr);
    zmh = DisplayHeight(zd, scr);
    XRRMonitorInfo *m = XRRGetMonitors(zd, zroot, True, &n);
    for (int i = 0; m && i < n; i++)
        if (i == 0 || m[i].primary) { zmx = m[i].x; zmy = m[i].y; zmw = m[i].width; zmh = m[i].height; }
    if (m) XRRFreeMonitors(m);
    const char *s = getenv("ZIG_SCALE");
    zscale = s ? atoi(s) : 0;
    if (zscale < 1 || zscale > 8) {
        zscale = (zmh + 270) / 540;
        if (zscale < 2) zscale = 2;
    }
    zlw = zmw / zscale;
    zlh = zmh / zscale;
    gc = XCreateGC(zd, zroot, 0, NULL);
    a_proto = XInternAtom(zd, "WM_PROTOCOLS", False);
    a_delete = XInternAtom(zd, "WM_DELETE_WINDOW", False);
    a_name = XInternAtom(zd, "_NET_WM_NAME", False);
    a_utf8 = XInternAtom(zd, "UTF8_STRING", False);
}

static void alloc_surface(Win *w) {
    if (w->img) { free(w->img->data); w->img->data = NULL; XDestroyImage(w->img); }
    free(w->px);
    free(w->shown);
    w->px = calloc(w->w, w->h);
    w->shown = calloc(w->w, w->h);
    int rw = w->w * zscale, rh = w->h * zscale;
    w->img = XCreateImage(zd, DefaultVisual(zd, DefaultScreen(zd)), DefaultDepth(zd, DefaultScreen(zd)),
                          ZPixmap, 0, malloc((size_t)rw * rh * 4), rw, rh, 32, rw * 4);
    w->full = 1;
}

void z_title(Win *w, const char *t) {
    XStoreName(zd, w->id, t);
    XChangeProperty(zd, w->id, a_name, a_utf8, 8, PropModeReplace, (const unsigned char *)t, strlen(t));
}

Win *z_open(const char *cls, const char *title, int x, int y, int w, int h, unsigned fl) {
    Win *v = calloc(1, sizeof *v);
    v->w = w;
    v->h = h;
    int s = zscale, placed = x >= 0 && y >= 0;
    XSetWindowAttributes at = { .background_pixmap = None, .bit_gravity = NorthWestGravity,
        .override_redirect = !!(fl & Z_POPUP),
        .event_mask = ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask
                      | PointerMotionMask | LeaveWindowMask | StructureNotifyMask };
    v->id = XCreateWindow(zd, zroot, placed ? zmx + x * s : zmx, placed ? zmy + y * s : zmy, w * s, h * s, 0,
                          CopyFromParent, InputOutput, CopyFromParent,
                          CWBackPixmap | CWBitGravity | CWOverrideRedirect | CWEventMask, &at);
    XClassHint ch = { (char *)cls, "Ziggurat" };
    XSetClassHint(zd, v->id, &ch);
    z_title(v, title);
    XSetWMProtocols(zd, v->id, &a_delete, 1);
    XSizeHints sh = { .flags = PMinSize | PResizeInc | PBaseSize, .min_width = 120 * s, .min_height = 60 * s,
                      .width_inc = s, .height_inc = s };
    if (fl & Z_FIXED) {
        sh.flags = PMinSize | PMaxSize;
        sh.min_width = sh.max_width = w * s;
        sh.min_height = sh.max_height = h * s;
    }
    if (placed) { sh.flags |= USPosition | PPosition; sh.x = zmx + x * s; sh.y = zmy + y * s; }
    XSetWMNormalHints(zd, v->id, &sh);
    XWMHints wh = { .flags = InputHint | StateHint, .input = !(fl & Z_DOCK), .initial_state = NormalState };
    XSetWMHints(zd, v->id, &wh);
    const char *type = fl & Z_DOCK ? "_NET_WM_WINDOW_TYPE_DOCK" : fl & Z_DIALOG ? "_NET_WM_WINDOW_TYPE_DIALOG"
                     : "_NET_WM_WINDOW_TYPE_NORMAL";
    Atom ta = XInternAtom(zd, type, False);
    XChangeProperty(zd, v->id, XInternAtom(zd, "_NET_WM_WINDOW_TYPE", False), XA_ATOM, 32, PropModeReplace,
                    (unsigned char *)&ta, 1);
    long pid = getpid();
    XChangeProperty(zd, v->id, XInternAtom(zd, "_NET_WM_PID", False), XA_CARDINAL, 32, PropModeReplace,
                    (unsigned char *)&pid, 1);
    alloc_surface(v);
    wins[nwins++] = v;
    zg = v;
    return v;
}

static const char *const *find_icon(const char *name) {
    for (int i = 0; zicons[i].name; i++)
        if (!strcmp(zicons[i].name, name)) return zicons[i].rows;
    return NULL;
}

static int hexv(char c) { return c == '.' ? CLEAR : c <= '9' ? c - '0' : c - 'A' + 10; }

void z_icon(Win *w, const char *name) {
    const char *const *r = find_icon(name);
    if (!r) return;
    enum { K = 3, N = 16 * K };
    static unsigned long d[2 + N * N];
    d[0] = d[1] = N;
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            int c = hexv(r[y / K][x / K]);
            d[2 + y * N + x] = c == CLEAR ? 0 : 0xFF000000UL | pal[c];
        }
    XChangeProperty(zd, w->id, XInternAtom(zd, "_NET_WM_ICON", False), XA_CARDINAL, 32, PropModeReplace,
                    (unsigned char *)d, 2 + N * N);
}

/* A solid shadow along the right and bottom edges. (Not dotted: a shape made of thousands of
 * pieces is sent to the screen piece by piece by simple graphics drivers, which freezes them.) */
void z_shadow_shape(Win *w, int n) {
    int s = zscale, bw = w->w - n, bh = w->h - n;
    XRectangle r[2] = { { 0, 0, bw * s, bh * s }, { n * s, n * s, bw * s, bh * s } };
    XShapeCombineRectangles(zd, w->id, ShapeBounding, 0, 0, r, 2, ShapeSet, Unsorted);
}

void z_present(Win *w) {
    int s = zscale, y0 = -1, y1 = -1;
    for (int y = 0; y < w->h; y++) {
        uint8_t *a = w->px + y * w->w, *b = w->shown + y * w->w;
        if (!w->full && !memcmp(a, b, w->w)) continue;
        memcpy(b, a, w->w);
        uint32_t *line = (uint32_t *)(w->img->data + (size_t)y * s * w->img->bytes_per_line), *o = line;
        for (int x = 0; x < w->w; x++)
            for (int k = 0; k < s; k++) *o++ = pal[a[x] & 15];
        for (int k = 1; k < s; k++)
            memcpy((char *)line + k * w->img->bytes_per_line, line, w->img->bytes_per_line);
        if (y0 < 0) y0 = y;
        y1 = y;
    }
    w->full = 0;
    if (y0 >= 0) XPutImage(zd, w->id, gc, w->img, 0, y0 * s, 0, y0 * s, w->w * s, (y1 - y0 + 1) * s);
    XFlush(zd);
}

static Win *win_of(Window id) {
    for (int i = 0; i < nwins; i++) if (wins[i]->id == id) return wins[i];
    return NULL;
}

int z_next(int ms, Ev *e) {
    long until = z_ms() + ms;
    for (;;) {
        while (!XPending(zd)) {
            long left = until - z_ms();
            if (left <= 0) { memset(e, 0, sizeof *e); return e->type = EV_TICK; }
            struct pollfd p = { ConnectionNumber(zd), POLLIN, 0 };
            if (poll(&p, 1, left) < 0 && errno != EINTR) exit(1);
            if (p.revents & (POLLHUP | POLLERR)) exit(0);
        }
        memset(e, 0, sizeof *e);
        XNextEvent(zd, &e->xe);
        XEvent *x = &e->xe;
        Win *w = e->win = win_of(x->xany.window);
        switch (x->type) {
        case Expose:
            if (w) XPutImage(zd, w->id, gc, w->img, x->xexpose.x, x->xexpose.y, x->xexpose.x, x->xexpose.y,
                             x->xexpose.width, x->xexpose.height);
            continue;
        case MappingNotify:
            XRefreshKeyboardMapping(&x->xmapping);
            continue;
        case ConfigureNotify:
            if (w) {
                int nw = (x->xconfigure.width + zscale - 1) / zscale, nh = (x->xconfigure.height + zscale - 1) / zscale;
                if (nw == w->w && nh == w->h) continue;
                w->w = nw;
                w->h = nh;
                alloc_surface(w);
                return e->type = EV_RESIZE;
            }
            return e->type = EV_OTHER;
        case ClientMessage:
            if (w && x->xclient.message_type == a_proto && (Atom)x->xclient.data.l[0] == a_delete)
                return e->type = EV_CLOSE;
            return e->type = EV_OTHER;
        case KeyPress: {
            unsigned used;
            e->mods = x->xkey.state;
            XkbLookupKeySym(zd, x->xkey.keycode, x->xkey.state & 0xFF, &used, &e->key);
            KeySym k = e->key;
            if (k >= XK_KP_0 && k <= XK_KP_9) e->ch = '0' + (k - XK_KP_0);
            else if (k == XK_KP_Add) e->ch = '+';
            else if (k == XK_KP_Subtract) e->ch = '-';
            else if (k == XK_KP_Multiply) e->ch = '*';
            else if (k == XK_KP_Divide) e->ch = '/';
            else if (k == XK_KP_Decimal) e->ch = '.';
            else if (k == XK_KP_Enter) e->key = XK_Return;
            else if (k >= 32 && k < 127) e->ch = k;
            return e->type = w ? EV_KEY : EV_OTHER;
        }
        case ButtonPress:
        case ButtonRelease:
            if (!w) return e->type = EV_OTHER;
            e->x = x->xbutton.x / zscale;
            e->y = x->xbutton.y / zscale;
            if (x->xbutton.x < 0) e->x = -1;
            if (x->xbutton.y < 0) e->y = -1;
            ui_mx = e->x;
            ui_my = e->y;
            e->button = x->xbutton.button;
            if (e->button >= 4 && e->button <= 7) {
                if (x->type == ButtonRelease) continue;
                e->button = e->button == 4 ? 1 : e->button == 5 ? -1 : 0;
                return e->type = EV_WHEEL;
            }
            return e->type = x->type == ButtonPress ? EV_DOWN : EV_UP;
        case MotionNotify:
            while (XCheckTypedWindowEvent(zd, x->xmotion.window, MotionNotify, x)) {}
            if (!w) continue;
            ui_mx = e->x = x->xmotion.x / zscale;
            ui_my = e->y = x->xmotion.y / zscale;
            e->mods = x->xmotion.state;
            return e->type = EV_MOVE;
        case LeaveNotify:
            if (!w || x->xcrossing.mode != NotifyNormal) continue;
            ui_mx = ui_my = e->x = e->y = -1;
            return e->type = EV_MOVE;
        default:
            return e->type = EV_OTHER;
        }
    }
}

/* ------------------------------------------------------------- drawing */

void pset(int x, int y, int c) {
    if (x >= 0 && y >= 0 && x < zg->w && y < zg->h) zg->px[y * zg->w + x] = c;
}

void rect(int x, int y, int w, int h, int c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > zg->w) w = zg->w - x;
    if (y + h > zg->h) h = zg->h - y;
    if (w <= 0) return;
    for (int i = 0; i < h; i++) memset(zg->px + (y + i) * zg->w + x, c, w);
}

void frame(int x, int y, int w, int h, int c) {
    rect(x, y, w, 1, c);
    rect(x, y + h - 1, w, 1, c);
    rect(x, y, 1, h, c);
    rect(x + w - 1, y, 1, h, c);
}

void shade(int x, int y, int w, int h, int c) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) if ((i + j) & 1) pset(i, j, c);
}

int dither(int x, int y, int a, int b, double t) {
    static const uint8_t m[8][8] = {
        { 0, 32, 8, 40, 2, 34, 10, 42 }, { 48, 16, 56, 24, 50, 18, 58, 26 }, { 12, 44, 4, 36, 14, 46, 6, 38 },
        { 60, 28, 52, 20, 62, 30, 54, 22 }, { 3, 35, 11, 43, 1, 33, 9, 41 }, { 51, 19, 59, 27, 49, 17, 57, 25 },
        { 15, 47, 7, 39, 13, 45, 5, 37 }, { 63, 31, 55, 23, 61, 29, 53, 21 } };
    return t * 64 > m[y & 7][x & 7] ? b : a;
}

static const uint8_t *glyph(unsigned cp) {
    int lo = 0, hi = ZFONT_N - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (zfont[m].cp == cp) return zfont[m].g;
        if (zfont[m].cp < cp) lo = m + 1; else hi = m - 1;
    }
    return cp == '?' ? zfont[0].g : glyph('?');
}

static unsigned utf8(const char **p) {
    const unsigned char *s = (const unsigned char *)*p;
    unsigned c = *s++;
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (n) c &= 0x3F >> n;
    while (n-- && (*s & 0xC0) == 0x80) c = c << 6 | (*s++ & 0x3F);
    *p = (const char *)s;
    return c;
}

int ulen(const char *s) {
    int n = 0;
    while (*s) { utf8(&s); n++; }
    return n;
}

static int is_rtl(unsigned c) { return c >= 0x590 && c < 0x700; }

int textn(int x, int y, const char *s, int max, int fg, int bg) {
    unsigned cp[256];
    int n = 0;
    while (*s && n < 256) cp[n++] = utf8(&s);
    if (n > max) { n = max; if (max > 2) cp[n - 1] = cp[n - 2] = '.'; }
    for (int i = 0; i < n; i++)             /* flip runs of Hebrew so they read right to left */
        if (is_rtl(cp[i])) {
            int j = i;
            while (j + 1 < n && (is_rtl(cp[j + 1]) || (cp[j + 1] == ' ' && j + 2 < n && is_rtl(cp[j + 2])))) j++;
            for (int a = i, b = j; a < b; a++, b--) { unsigned t = cp[a]; cp[a] = cp[b]; cp[b] = t; }
            i = j;
        }
    for (int i = 0; i < n; i++, x += 8) {
        if (bg != CLEAR) rect(x, y, 8, 8, bg);
        const uint8_t *g = glyph(cp[i]);
        for (int r = 0; r < 8; r++)
            for (int b = 0; b < 8; b++) if (g[r] & (0x80 >> b)) pset(x + b, y + r, fg);
    }
    return x;
}

int text(int x, int y, const char *s, int fg, int bg) { return textn(x, y, s, 256, fg, bg); }

void bigtext(int x, int y, const char *s, int fg, int k) {
    while (*s) {
        const uint8_t *g = glyph(utf8(&s));
        for (int r = 0; r < 8; r++)
            for (int b = 0; b < 8; b++) if (g[r] & (0x80 >> b)) rect(x + b * k, y + r * k, k, k, fg);
        x += 8 * k;
    }
}

void icon(int x, int y, const char *name) {
    const char *const *r = find_icon(name);
    if (!r) return;
    for (int j = 0; j < 16; j++)
        for (int i = 0; i < 16; i++) { int c = hexv(r[j][i]); if (c != CLEAR) pset(x + i, y + j, c); }
}

/* A double-line text frame with a title and [X], like the window borders. */
void box(int x, int y, int cols, int rows, const char *title, int edge, int bg) {
    rect(x, y, cols * 8, rows * 8, bg);
    for (int i = 1; i < cols - 1; i++) {
        text(x + i * 8, y, "═", edge, CLEAR);
        text(x + i * 8, y + (rows - 1) * 8, "═", edge, CLEAR);
    }
    for (int i = 1; i < rows - 1; i++) {
        text(x, y + i * 8, "║", edge, CLEAR);
        text(x + (cols - 1) * 8, y + i * 8, "║", edge, CLEAR);
    }
    text(x, y, "╔", edge, CLEAR);
    text(x + (cols - 1) * 8, y, "╗", edge, CLEAR);
    text(x, y + (rows - 1) * 8, "╚", edge, CLEAR);
    text(x + (cols - 1) * 8, y + (rows - 1) * 8, "╝", edge, CLEAR);
    int n = ulen(title) + 2;
    rect(x + (cols - n) / 2 * 8, y, n * 8, 8, edge);
    text(x + ((cols - n) / 2 + 1) * 8, y, title, WHITE, CLEAR);
    text(x + (cols - 5) * 8, y, "[X]", over(x + (cols - 5) * 8, y, 24, 8) ? WHITE : RED,
         over(x + (cols - 5) * 8, y, 24, 8) ? RED : bg);
}

/* Solid blocks for the used part, light shade for the rest. */
void bar(int x, int y, int cells, int pct, int fg, int bg) {
    int full = (cells * 8 * pct + 50) / 100;
    if (full > cells * 8) full = cells * 8;
    for (int i = 0; i < cells; i++) text(x + i * 8, y, "░", bg, CLEAR);
    rect(x, y, full, 8, fg);
}

int over(int x, int y, int w, int h) {
    return ui_mx >= x && ui_my >= y && ui_mx < x + w && ui_my < y + h && (!ui || !ui->win || ui->win == zg);
}

int hit(int x, int y, int w, int h) {
    return ui && ui->type == EV_DOWN && ui->button == 1 && over(x, y, w, h);
}

int button(int x, int y, const char *label, int fg, int bg) {
    int w = ulen(label) * 8 + 12, hot = over(x, y, w, 13);
    rect(x, y, w, 13, hot ? YELLOW : bg);
    text(x + 6, y + 3, label, hot ? RED : fg, CLEAR);
    return hit(x, y, w, 13);
}

/* ------------------------------------------------------------- programs */

int run_wait(const char *const *argv, char *out, int cap) {
    int p[2], n = 0, st = -1;
    if (pipe2(p, O_CLOEXEC)) return -1;
    pid_t pid = fork();
    if (pid == 0) {
        int nul = open("/dev/null", O_RDONLY);
        dup2(nul, 0);
        dup2(p[1], 1);
        dup2(p[1], 2);
        setenv("LC_ALL", "C.UTF-8", 1);
        setenv("LANGUAGE", "C", 1);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    close(p[1]);
    char junk[4096];
    for (;;) {
        int room = cap - 1 - n;
        ssize_t r = room > 0 ? read(p[0], out + n, room) : read(p[0], junk, sizeof junk);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        if (room > 0) n += r;
    }
    close(p[0]);
    if (cap > 0) out[n] = 0;
    if (pid < 0) return -1;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128;
}

static void *job_main(void *p) {
    Job *j = p;
    j->code = run_wait((const char *const *)j->argv, j->out, sizeof j->out);
    __sync_synchronize();
    j->state = JOB_DONE;
    return NULL;
}

void job_start(Job *j, const char *const *argv) {
    if (j->state == JOB_RUNNING) return;
    int i = 0;
    for (; i < 14; i++) { free(j->argv[i]); j->argv[i] = NULL; }
    for (i = 0; argv[i] && i < 13; i++) j->argv[i] = strdup(argv[i]);
    j->out[0] = 0;
    j->state = JOB_RUNNING;
    pthread_t t;
    if (pthread_create(&t, NULL, job_main, j)) { j->code = -1; j->state = JOB_DONE; return; }
    pthread_detach(t);
}

void launch(const char *cmd) {
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        if (fork() == 0) {
            const char *home = getenv("HOME");
            if (home && chdir(home)) {}
            int nul = open("/dev/null", O_RDWR);
            dup2(nul, 0);
            dup2(nul, 1);
            dup2(nul, 2);
            execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
        }
        _exit(0);
    }
    if (pid > 0) waitpid(pid, NULL, 0);
}

char *data_path(const char *name, char *buf, int cap) {
    const char *home = getenv("HOME");
    snprintf(buf, cap, "%s/.local", home ? home : "/tmp");
    mkdir(buf, 0755);
    strncat(buf, "/share", cap - strlen(buf) - 1);
    mkdir(buf, 0755);
    strncat(buf, "/ziggurat", cap - strlen(buf) - 1);
    mkdir(buf, 0755);
    snprintf(buf + strlen(buf), cap - strlen(buf), "/%s", name);
    return buf;
}
