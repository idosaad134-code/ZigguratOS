/* What Ziggurat Script can do with the screen, the keyboard, sound and the desktop. */
#include "zs.h"
#include <ctype.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <termios.h>
#include <unistd.h>
#include <X11/XKBlib.h>
#include <X11/extensions/XTest.h>
#include <X11/Xutil.h>

#define F(name) static Value name(Value *a, int n)
#define U (void)a; (void)n
#define I(k, what) ((int)whole(a[k], what))

/* ------------------------------------------------------------- the window */
static Win *win, fb;                            /* fb: what the program draws on; win shows it, enlarged */
static int zoom = 1, closed, mx, my, buttons, clicks[4], wheel, fps = 60, late;
static long last_show;
static char held[24][16], queue_[32][16], typed[256];
static int nheld, nq;

static void need_screen(void) {
    if (zd) return;
    if (!getenv("DISPLAY")) zs_fail("this needs the desktop, and it isn't running");
    z_init();
    XkbSetDetectableAutoRepeat(zd, True, NULL);
}
static void need_window(void) { if (!win) zs_fail("open a window first: WINDOW(320, 200, \"Title\");"); zg = &fb; }
static int col(Value v) { long long c = whole(v, "the colour"); return c < 0 ? CLEAR : VGAC(c & 15); }

static void key_name(KeySym k, char *o) {
    static const struct { KeySym k; const char *n; } t[] = { { XK_Left, "LEFT" }, { XK_Right, "RIGHT" }, { XK_Up, "UP" }, { XK_Down, "DOWN" }, { XK_space, "SPACE" }, { XK_Return, "ENTER" }, { XK_KP_Enter, "ENTER" },
        { XK_Escape, "ESC" }, { XK_Tab, "TAB" }, { XK_BackSpace, "BACKSPACE" }, { XK_Delete, "DELETE" }, { XK_Home, "HOME" }, { XK_End, "END" }, { XK_Prior, "PAGEUP" }, { XK_Next, "PAGEDOWN" },
        { XK_Shift_L, "SHIFT" }, { XK_Shift_R, "SHIFT" }, { XK_Control_L, "CTRL" }, { XK_Control_R, "CTRL" }, { XK_Alt_L, "ALT" } };
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++) if (t[i].k == k) { strcpy(o, t[i].n); return; }
    if (k > 32 && k < 127) { o[0] = toupper(k); o[1] = 0; return; }
    if (k >= XK_KP_0 && k <= XK_KP_9) { o[0] = '0' + k - XK_KP_0; o[1] = 0; return; }
    if (k >= XK_F1 && k <= XK_F12) { sprintf(o, "F%d", (int)(k - XK_F1 + 1)); return; }
    snprintf(o, 16, "%.15s", XKeysymToString(k) ? XKeysymToString(k) : "?");
}

static void hold(const char *k, int on) {
    for (int i = 0; i < nheld; i++) if (!strcmp(held[i], k)) { if (!on) { memmove(held + i, held + i + 1, sizeof held[0] * (--nheld - i)); } return; }
    if (on && nheld < 24) strcpy(held[nheld++], k);
}

static void take(Ev *e) {
    char k[16];
    switch (e->type) {
    case EV_CLOSE: closed = 1; break;
    case EV_KEY:
        key_name(e->key, k);
        if (!strcmp(k, "ESC")) closed = 1;
        hold(k, 1);
        if (nq < 32) strcpy(queue_[nq++], k);
        if (strlen(typed) + 8 < sizeof typed) strcat(typed, e->text);
        break;
    case EV_OTHER:
        if (e->xe.type == KeyRelease) { unsigned u; KeySym s; XkbLookupKeySym(zd, e->xe.xkey.keycode, 0, &u, &s); key_name(s, k); hold(k, 0); }
        else if (e->xe.type == FocusOut) nheld = 0;
        break;
    case EV_DOWN: if (e->button < 4) { buttons |= 1 << e->button; clicks[e->button]++; } /* fall through */
    case EV_MOVE: if (e->x >= 0) { mx = e->x / zoom; my = e->y / zoom; } break;
    case EV_UP: if (e->button < 4) buttons &= ~(1 << e->button); break;
    case EV_WHEEL: wheel += e->button; break;
    }
}

static void pump(int ms) {
    Ev e;
    long end = z_ms() + ms;
    do {
        long left = end - z_ms();
        if (z_next(left > 0 ? left : 0, &e) == EV_TICK) return;
        take(&e);
    } while (z_ms() < end || XPending(zd));
}

static void present(void) {
    for (int y = 0; y < win->h; y++) {
        uint8_t *o = win->px + y * win->w, *s = fb.px + y / zoom * fb.w;
        if (y % zoom) { memcpy(o, o - win->w, win->w); continue; }
        if (zoom == 1) memcpy(o, s, win->w);
        else for (int x = 0; x < fb.w; x++) memset(o + x * zoom, s[x], zoom);
    }
    z_present(win);
}

F(g_window) {
    int w = I(0, "the width"), h = I(1, "the height");
    need_screen();
    if (w < 16 || h < 16 || w > 2000 || h > 1500) zs_fail("a window has to be between 16 x 16 and 2000 x 1500");
    if (win) { z_close(win); free(fb.px); win = NULL; }
    zoom = n > 3 ? I(3, "the zoom") : 1;
    if (n < 4) while (w * (zoom + 1) <= 488 && h * (zoom + 1) <= 330 && w * (zoom + 1) <= zlw - 30 && h * (zoom + 1) <= zlh - 64) zoom++;
    if (zoom < 1) zoom = 1;
    win = z_app("zs", n > 2 ? textof(a[2], "the title") : "Ziggurat Script", "studio", w * zoom, h * zoom, Z_FIXED);
    XWindowAttributes at;
    XGetWindowAttributes(zd, win->id, &at);
    XSelectInput(zd, win->id, at.your_event_mask | FocusChangeMask);
    fb.w = w;
    fb.h = h;
    fb.px = malloc(w * h);
    memset(fb.px, VGAC(0), w * h);
    closed = nheld = nq = late = 0;
    last_show = z_ms();
    present();
    zg = &fb;
    return NILV;
}
F(g_opened) { U; if (!win) return INTV(0); pump(0); if (closed) XUnmapWindow(zd, win->id), XFlush(zd); return INTV(!closed); }
F(g_show) {
    U;
    need_window();
    zs_flush();
    if (closed && ++late > 120) exit(0);        /* the window is gone and the program doesn't look */
    if (!closed) present();
    long due = last_show + 1000 / fps, now = z_ms();
    pump(due > now ? due - now : 0);
    last_show = z_ms() - due > 200 ? z_ms() : due;
    zg = &fb;
    return NILV;
}
F(g_fps) { U; fps = I(0, "the speed"); if (fps < 1) fps = 1; if (fps > 240) fps = 240; return NILV; }
F(g_title) { U; need_window(); z_title(win, textof(a[0], "the title")); return NILV; }
F(g_width) { U; need_window(); return INTV(fb.w); }
F(g_height) { U; need_window(); return INTV(fb.h); }
F(g_cls) { need_window(); memset(fb.px, n ? col(a[0]) == CLEAR ? VGAC(0) : col(a[0]) : VGAC(0), fb.w * fb.h); return NILV; }
#define DRAWS need_window(); int c = col(a[n - 1]); if (c == CLEAR) return NILV
F(g_pixel) { DRAWS; pset(I(0, "x"), I(1, "y"), c); return NILV; }
F(g_line) {
    DRAWS;
    double x0 = num(a[0], "x1"), y0 = num(a[1], "y1"), x1 = num(a[2], "x2"), y1 = num(a[3], "y2");
    double big = fmax(fmax(fabs(x0), fabs(y0)), fmax(fabs(x1), fabs(y1)));
    if (big > 20000) return NILV;
    line(x0, y0, x1, y1, c);
    return NILV;
}
F(g_rect) { DRAWS; rect(I(0, "x"), I(1, "y"), I(2, "the width"), I(3, "the height"), c); return NILV; }
F(g_frame) { DRAWS; frame(I(0, "x"), I(1, "y"), I(2, "the width"), I(3, "the height"), c); return NILV; }
F(g_circle) {
    DRAWS;
    int cx = I(0, "x"), cy = I(1, "y"), r = I(2, "the size"), x = r, y = 0, e = 1 - r;
    if (r < 0 || r > 5000) return NILV;
    while (x >= y) {
        pset(cx + x, cy + y, c); pset(cx - x, cy + y, c); pset(cx + x, cy - y, c); pset(cx - x, cy - y, c);
        pset(cx + y, cy + x, c); pset(cx - y, cy + x, c); pset(cx + y, cy - x, c); pset(cx - y, cy - x, c);
        y++;
        if (e < 0) e += 2 * y + 1; else { x--; e += 2 * (y - x) + 1; }
    }
    return NILV;
}
F(g_disc) {
    DRAWS;
    int cx = I(0, "x"), cy = I(1, "y"), r = I(2, "the size");
    if (r < 0 || r > 5000) return NILV;
    for (int y = -r; y <= r; y++) { int w = sqrt((double)r * r - y * y + r); rect(cx - w, cy + y, 2 * w + 1, 1, c); }
    return NILV;
}
F(g_text) {
    need_window();
    Value t = to_text(a[2]);
    int c = col(a[3]), k = n > 4 ? I(4, "the size") : 1, x = I(0, "x"), y = I(1, "y");
    if (c != CLEAR && k > 0) { if (k == 1) text(x, y, t.s->s, c, CLEAR); else bigtext(x, y, t.s->s, c, k); }
    drop(t);
    return NILV;
}
F(g_get) { U; need_window(); int c = pget(I(0, "x"), I(1, "y")); return INTV(c < 0 ? -1 : c - 32); }

typedef struct { int w, h; uint8_t *px; } Spr;
static Spr *spr;
static int nspr;

static int digit(char c) { return c >= '0' && c <= '9' ? VGAC(c - '0') : c >= 'A' && c <= 'F' ? VGAC(c - 'A' + 10) : c >= 'a' && c <= 'f' ? VGAC(c - 'a' + 10) : CLEAR; }
static int new_sprite(int w, int h) {
    if (nspr % 32 == 0) spr = realloc(spr, sizeof(Spr) * (nspr + 32));
    spr[nspr] = (Spr){ w, h, malloc(w * h + 1) };
    memset(spr[nspr].px, CLEAR, w * h);
    return nspr++;
}
F(g_sprite) {
    U;
    Value l = a[0], own = NILV;
    if (l.t == T_STR) {                         /* one text with several lines */
        const char *s = l.s->s;
        l = own = list_new();
        while (*s) { int k = strcspn(s, "\n"); if (k) list_add(own, str_n(s, k)); s += k + (s[k] == '\n'); }
    }
    if (l.t != T_LIST || !l.l->n) zs_fail("SPRITE needs a list of lines, like [\"..EE..\", \".EEEE.\"]");
    int w = 0, h = l.l->n;
    for (int i = 0; i < h; i++) { int k = strlen(textof(l.l->v[i], "every line of a sprite")); if (k > w) w = k; }
    int id = new_sprite(w, h);
    for (int y = 0; y < h; y++) { const char *s = l.l->v[y].s->s; for (int x = 0; s[x]; x++) spr[id].px[y * w + x] = digit(s[x]); }
    drop(own);
    return INTV(id);
}
static void blit(int id, int x, int y, int k, int flip) {
    if (id < 0 || id >= nspr) zs_fail("there is no sprite number %d", id);
    Spr *s = &spr[id];
    if (x >= fb.w || y >= fb.h || x + s->w * k <= 0 || y + s->h * k <= 0) return;
    for (int j = 0; j < s->h; j++)
        for (int i = 0; i < s->w; i++) {
            int c = s->px[(flip & 2 ? s->h - 1 - j : j) * s->w + (flip & 1 ? s->w - 1 - i : i)];
            if (c == CLEAR) continue;
            if (k == 1) pset(x + i, y + j, c); else rect(x + i * k, y + j * k, k, k, c);
        }
}
F(g_draw) { need_window(); blit(I(0, "the sprite"), I(1, "x"), I(2, "y"), n > 3 ? I(3, "the zoom") : 1, n > 4 ? I(4, "the flip") : 0); return NILV; }
F(g_tiles) {                                    /* TILES(lines, {"#": wall}, x, y, size) */
    U;
    need_window();
    if (a[0].t != T_LIST || a[1].t != T_MAP) zs_fail("TILES needs a list of lines and a map of sprites");
    int x0 = I(2, "x"), y0 = I(3, "y"), z = I(4, "the size"), id[256];
    if (z < 1) return NILV;
    memset(id, -1, sizeof id);
    for (int i = 0; i < a[1].m->n; i++) if (a[1].m->p[i].v.t == T_INT) id[(unsigned char)a[1].m->p[i].k->s[0]] = a[1].m->p[i].v.i;
    for (int j = 0; j < a[0].l->n; j++) {
        int y = y0 + j * z;
        if (y <= -z || y >= fb.h) continue;
        if (a[0].l->v[j].t == T_LIST) {
            List *r = a[0].l->v[j].l;
            for (int i = x0 < 0 ? -x0 / z : 0; i < r->n && x0 + i * z < fb.w; i++) { int k = r->v[i].t == T_STR ? id[(unsigned char)r->v[i].s->s[0]] : -1; if (k >= 0) blit(k, x0 + i * z, y, 1, 0); }
            continue;
        }
        if (a[0].l->v[j].t != T_STR) continue;
        Str *s = a[0].l->v[j].s;
        for (int i = x0 < 0 ? -x0 / z : 0; i < s->len && x0 + i * z < fb.w; i++) { int k = id[(unsigned char)s->s[i]]; if (k >= 0) blit(k, x0 + i * z, y, 1, 0); }
    }
    return NILV;
}
F(g_icon) {
    need_window();
    const char *const *r = icon_rows(textof(a[0], "the name"));
    int k = n > 3 ? I(3, "the zoom") : 1;
    if (!r) zs_fail("there is no icon called %s", textof(a[0], ""));
    for (int j = 0; j < 16; j++) for (int i = 0; i < 16; i++) { int c = digit(r[j][i]); if (c != CLEAR) rect(I(1, "x") + i * k, I(2, "y") + j * k, k, k, c); }
    return NILV;
}
F(g_picture) {
    static char have[600];
    static int id = -1, w, h;
    const char *p = textof(a[0], "the file");
    char full[600];
    need_window();
    snprintf(full, sizeof full, "%s%s", p[0] == '~' ? home_dir() : "", p + (p[0] == '~'));
    Pic q;
    if (id < 0 || strcmp(have, full) || (n > 4 && (w != I(3, "") || h != I(4, "")))) {
        if (!pic_load(full, &q)) zs_fail("can't open the picture %s", p);
        w = n > 3 ? I(3, "the width") : q.w;
        h = n > 4 ? I(4, "the height") : n > 3 ? q.h * w / q.w : q.h;
        if (w < 1 || h < 1 || w > 3000 || h > 3000) zs_fail("that size doesn't work for a picture");
        id = new_sprite(w, h);
        pic_dither(&q, w, h, spr[id].px, 2);
        for (int i = 0; i < w * h; i++) spr[id].px[i] = VGAC(spr[id].px[i]);
        free(q.px);
        strcpy(have, full);
    }
    blit(id, I(1, "x"), I(2, "y"), 1, 0);
    return NILV;
}

/* ------------------------------------------------------------- keys and mouse */
F(g_keydown) { U; need_window(); const char *k = textof(a[0], "the key"); for (int i = 0; i < nheld; i++) if (!strcasecmp(held[i], k)) return INTV(1); return INTV(0); }
F(g_key) {
    U;
    zs_flush();
    if (win) { if (!nq) { pump(0); zg = &fb; } if (!nq) return str_v(""); Value r = str_v(queue_[0]); memmove(queue_, queue_ + 1, sizeof queue_[0] * --nq); return r; }
    struct termios o, t;                        /* without a window: wait for a key in the terminal */
    char b[16];
    if (tcgetattr(0, &o)) { int c = getchar(); if (c < 0) return NILV; b[0] = toupper(c); return str_n(c == '\n' ? "ENTER" : c == ' ' ? "SPACE" : b, c == '\n' || c == ' ' ? 5 : 1); }
    t = o;
    t.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(0, TCSANOW, &t);
    int k = read(0, b, sizeof b - 1);
    tcsetattr(0, TCSANOW, &o);
    if (k <= 0) return NILV;
    b[k] = 0;
    if (!strcmp(b, "\033[A")) return str_v("UP");
    if (!strcmp(b, "\033[B")) return str_v("DOWN");
    if (!strcmp(b, "\033[C")) return str_v("RIGHT");
    if (!strcmp(b, "\033[D")) return str_v("LEFT");
    if (k == 1) { if (b[0] == '\n' || b[0] == '\r') return str_v("ENTER"); if (b[0] == ' ') return str_v("SPACE"); if (b[0] == 27) return str_v("ESC"); if (b[0] == 9) return str_v("TAB"); if (b[0] == 127 || b[0] == 8) return str_v("BACKSPACE"); b[0] = toupper((unsigned char)b[0]); }
    return str_v(b);
}
F(g_typed) { U; need_window(); pump(0); zg = &fb; Value r = str_v(typed); typed[0] = 0; return r; }
F(g_mousex) { U; need_window(); return INTV(mx); }
F(g_mousey) { U; need_window(); return INTV(my); }
F(g_mousedown) { need_window(); int b = n ? I(0, "the button") : 1; return INTV(b > 0 && b < 4 && (buttons >> b & 1)); }
F(g_clicked) { need_window(); int b = n ? I(0, "the button") : 1; if (b < 1 || b > 3 || !clicks[b]) return INTV(0); clicks[b]--; return INTV(1); }
F(g_wheel) { U; need_window(); int w = wheel; wheel = 0; return INTV(w); }
F(g_sleep) { U; int ms = I(0, "the time"); zs_flush(); if (ms <= 0) return NILV; if (win && !closed) { present(); pump(ms); zg = &fb; } else usleep(ms * 1000L); return NILV; }

/* ------------------------------------------------------------- sound */
static FILE *speaker;
static double pitch(Value v) {
    if (v.t != T_STR) return num(v, "the pitch");
    const char *s = v.s->s;
    static const int semi[] = { 9, 11, 0, 2, 4, 5, 7 };
    if (toupper(*s) < 'A' || toupper(*s) > 'G') return 0;       /* "-" is a pause */
    int k = semi[toupper(*s) - 'A'], o = 4;
    s++;
    if (*s == '#') { k++; s++; } else if (*s == 'b') { k--; s++; }
    if (isdigit((unsigned char)*s)) o = *s - '0';
    return 440 * pow(2, (k - 9) / 12.0 + o - 4);
}
static void tone(double f, int ms, double vol) {
    if (!speaker) {
        signal(SIGPIPE, SIG_IGN);
        speaker = popen("pacat --raw --format=s16le --rate=22050 --channels=1 --latency-msec=40 2>/dev/null", "w");
        if (!speaker) return;
        setvbuf(speaker, NULL, _IONBF, 0);
        fcntl(fileno(speaker), F_SETFL, O_NONBLOCK);
        fcntl(fileno(speaker), F_SETPIPE_SZ, 1 << 20);
    }
    if (ms > 5000) ms = 5000;
    int k = 22050L * ms / 1000;
    int16_t *b = malloc(k * 2 + 2);
    double ph = 0;
    for (int i = 0; i < k; i++) {
        double env = fmin(1, fmin(i / 40.0, (k - i) / 200.0));
        ph += f / 22050;
        b[i] = f > 0 ? (ph - floor(ph) < .5 ? 1 : -1) * 6500 * env * vol : 0;
    }
    if (write(fileno(speaker), b, k * 2) < 0) {}
    free(b);
}
F(g_beep) { double v = n > 2 ? num(a[2], "the volume") : 1; tone(pitch(a[0]), n > 1 ? I(1, "the time") : 150, v < 0 ? 0 : v > 3 ? 3 : v); return NILV; }
F(g_tune) {
    char *s = strdup(textof(a[0], "the notes")), *ctx;
    int ms = n > 1 ? I(1, "the time") : 200;
    for (char *t = strtok_r(s, " ", &ctx); t; t = strtok_r(NULL, " ", &ctx)) { char *c = strchr(t, ':'); double k = 1; if (c) { *c = 0; k = atof(c + 1); } Value v = str_v(t); tone(pitch(v), ms * k, 1); drop(v); }
    free(s);
    return NILV;
}
F(g_play) { U; const char *s = textof(a[0], "the sound"); if (strchr(s, '.') || strchr(s, '/')) { char *q = quote(s[0] == '~' ? s + 2 : s), c[1400]; snprintf(c, sizeof c, "%s mpv --no-video --really-quiet %s", s[0] == '~' ? "cd;" : "", q); free(q); char cwd[600]; if (s[0] != '/' && s[0] != '~' && getcwd(cwd, sizeof cwd)) { char *d = quote(cwd), e[2100]; snprintf(e, sizeof e, "cd %s; %s", d, c); free(d); launch(e); } else launch(c); } else play_sound(s); return NILV; }

/* ------------------------------------------------------------- the desktop */
F(d_notify) { Value t = to_text(a[0]), m = n > 1 ? to_text(a[1]) : str_v(""); notify(t.s->s, m.s->s, n > 2 ? textof(a[2], "the icon") : "studio"); drop(t); drop(m); return NILV; }
F(d_open) {
    U;
    const char *s = textof(a[0], "what to open");
    for (int i = 0; i < nzapps; i++) if (!strcasecmp(zapps[i].id, s) || !strcasecmp(zapps[i].name, s)) { launch(zapps[i].cmd); return NILV; }
    if (strstr(s, "://") || (!strchr(s, '/') && strchr(s, '.') && access(s, F_OK))) { char *q = quote(s), c[1300]; snprintf(c, sizeof c, "web %s", q); free(q); launch(c); return NILV; }
    char p[1200];
    if (s[0] == '~') snprintf(p, sizeof p, "%s%s", home_dir(), s + 1);
    else if (!full_path(s, p, sizeof p)) zs_fail("there is no app or file called %s", s);
    open_path(p);
    return NILV;
}
F(d_ask) { need_screen(); zs_flush(); Value t = to_text(a[0]); int k = ask("Question", "studio", t.s->s, n > 1 ? textof(a[1], "the first button") : "Yes", n > 1 ? n > 2 ? textof(a[2], "the second button") : NULL : "No", NULL); drop(t); return INTV(k == 0); }
F(d_asktext) { char b[600] = ""; need_screen(); zs_flush(); if (n > 1) { Value t = to_text(a[1]); snprintf(b, sizeof b, "%s", t.s->s); drop(t); } return ask_text("Question", textof(a[0], "the question"), b, sizeof b, 0) ? str_v(b) : NILV; }
F(d_askfile) { char p[1200] = ""; need_screen(); zs_flush(); return ask_file(n ? textof(a[0], "the title") : "Choose a file", p, sizeof p, 0, "") ? str_v(p) : NILV; }
F(d_windows) { U; need_screen(); static Task t[60]; int k = wm_tasks(t, 60); Value r = list_new(); for (int i = 0; i < k; i++) list_add(r, str_v(t[i].title)); return r; }
static Window find_window(Value v) {
    static Task t[60];
    const char *s = textof(v, "the window's title");
    need_screen();
    int k = wm_tasks(t, 60);
    for (int i = 0; i < k; i++) if (!strcmp(t[i].title, s)) return t[i].w;
    for (int i = 0; i < k; i++) if (strcasestr(t[i].title, s)) return t[i].w;
    zs_fail("there is no window called %s", s);
}
static void settle(void) { XSync(zd, False); usleep(120000); }
F(d_focus) { U; Window w = find_window(a[0]); wm_tell(w, "_NET_ACTIVE_WINDOW", 2, CurrentTime, 0, 0, 0); settle(); return NILV; }
F(d_close) { U; Window w = find_window(a[0]); wm_tell(w, "_NET_CLOSE_WINDOW", CurrentTime, 2, 0, 0, 0); settle(); return NILV; }
F(d_place) { U; Window w = find_window(a[0]); wm_tell(w, "_NET_MOVERESIZE_WINDOW", NorthWestGravity | 0xF << 8 | 2 << 12, I(1, "x"), I(2, "y"), I(3, "the width"), I(4, "the height")); settle(); return NILV; }
F(d_desktop) { U; need_screen(); wm_tell(zroot, "_NET_CURRENT_DESKTOP", I(0, "the desktop") - 1, CurrentTime, 0, 0, 0); settle(); return NILV; }

static KeyCode code_for(KeySym k, int *shift) {
    KeyCode c = XKeysymToKeycode(zd, k);
    *shift = c && XkbKeycodeToKeysym(zd, c, 0, 0) != k && XkbKeycodeToKeysym(zd, c, 0, 1) == k;
    return c;
}
static void tap(KeySym k) {
    int sh, spare = 0;
    KeyCode c = code_for(k, &sh), s = XKeysymToKeycode(zd, XK_Shift_L);
    if (!c) {                                   /* not on this keyboard: borrow an unused key for a moment */
        int lo, hi, per;
        XDisplayKeycodes(zd, &lo, &hi);
        KeySym *m = XGetKeyboardMapping(zd, lo, hi - lo + 1, &per);
        for (int i = hi; i >= lo && !spare; i--) { int used = 0; for (int j = 0; j < per; j++) used |= m[(i - lo) * per + j] != 0; if (!used) spare = i; }
        XFree(m);
        if (!spare) return;
        KeySym two[2] = { k, k };
        XChangeKeyboardMapping(zd, spare, 2, two, 1);
        XSync(zd, False);
        usleep(30000);
        c = spare;
    }
    if (sh) XTestFakeKeyEvent(zd, s, True, 0);
    XTestFakeKeyEvent(zd, c, True, 0);
    XTestFakeKeyEvent(zd, c, False, 0);
    if (sh) XTestFakeKeyEvent(zd, s, False, 0);
    XSync(zd, False);
    usleep(spare ? 40000 : 8000);
    if (spare) { KeySym none[2] = { 0, 0 }; XChangeKeyboardMapping(zd, spare, 2, none, 1); XSync(zd, False); }
}
F(d_type) {
    U;
    need_screen();
    Value t = to_text(a[0]);
    for (const char *s = t.s->s; *s;) { unsigned c = utf8_next(&s); tap(c == '\n' ? XK_Return : c == '\t' ? XK_Tab : c < 256 ? c : 0x01000000 | c); }
    drop(t);
    return NILV;
}
F(d_press) {                                    /* PRESS("ctrl+shift+t") */
    U;
    need_screen();
    char *s = strdup(textof(a[0], "the keys")), *ctx;
    KeyCode k[8];
    int m = 0;
    for (char *t = strtok_r(s, "+", &ctx); t && m < 8; t = strtok_r(NULL, "+", &ctx)) {
        static const struct { const char *n; KeySym k; } names[] = { { "ctrl", XK_Control_L }, { "shift", XK_Shift_L }, { "alt", XK_Alt_L }, { "win", XK_Super_L }, { "enter", XK_Return }, { "esc", XK_Escape }, { "space", XK_space },
            { "tab", XK_Tab }, { "left", XK_Left }, { "right", XK_Right }, { "up", XK_Up }, { "down", XK_Down }, { "backspace", XK_BackSpace }, { "delete", XK_Delete }, { "home", XK_Home }, { "end", XK_End }, { "pageup", XK_Prior }, { "pagedown", XK_Next } };
        KeySym y = 0;
        for (unsigned i = 0; i < sizeof names / sizeof *names; i++) if (!strcasecmp(names[i].n, t)) y = names[i].k;
        if (!y && strlen(t) == 1) y = tolower((unsigned char)*t);
        if (!y) y = XStringToKeysym(t);
        KeyCode c = y ? XKeysymToKeycode(zd, y) : 0;
        if (!c) { char b[40]; snprintf(b, sizeof b, "%s", t); free(s); zs_fail("there is no key called %s", b); }
        k[m++] = c;
    }
    free(s);
    for (int i = 0; i < m; i++) XTestFakeKeyEvent(zd, k[i], True, 0);
    for (int i = m - 1; i >= 0; i--) XTestFakeKeyEvent(zd, k[i], False, 0);
    settle();
    return NILV;
}
F(d_mouse) { U; need_screen(); XTestFakeMotionEvent(zd, -1, I(0, "x"), I(1, "y"), 0); XSync(zd, False); return NILV; }
F(d_click) { need_screen(); int b = n ? I(0, "the button") : 1; XTestFakeButtonEvent(zd, b, True, 0); XTestFakeButtonEvent(zd, b, False, 0); settle(); return NILV; }
F(d_screenw) { U; need_screen(); return INTV(DisplayWidth(zd, DefaultScreen(zd))); }
F(d_screenh) { U; need_screen(); return INTV(DisplayHeight(zd, DefaultScreen(zd))); }
F(d_shot) { U; const char *p = textof(a[0], "the file"); char f[1200], o[300]; snprintf(f, sizeof f, "%s%s", p[0] == '~' ? home_dir() : "", p + (p[0] == '~')); const char *v[] = { "scrot", "-o", f, NULL }; if (run_wait(v, o, sizeof o)) zs_fail("can't save the picture as %s", p); return NILV; }
F(d_clip) { if (n) { Value t = to_text(a[0]); clip_set(t.s->s); drop(t); return NILV; } char *s = clip_get(); Value r = str_v(s); free(s); return r; }
F(d_setting) {
    const char *k = textof(a[0], "the name of the setting");
    if (n < 2) { char *s = conf_get(k, ""); Value r = str_v(s); free(s); return r; }
    Value t = to_text(a[1]);
    need_screen();
    if (!strcmp(k, "theme")) theme_set(t.s->s); else { conf_set(k, t.s->s); settings_changed(); }
    drop(t);
    return NILV;
}

void zs_close(void) { closed = 1; if (win) { XUnmapWindow(zd, win->id); XFlush(zd); } }

void zs_finish(void) {
    if (win && !closed) {                       /* a drawing should stay on the screen */
        zg = &fb;
        present();
        while (!closed) pump(1000);
    }
    if (speaker) { fcntl(fileno(speaker), F_SETFL, 0); pclose(speaker); }
}

const Builtin zs_api[] = {
    { "WINDOW", g_window, 2, 4, "WINDOW(width, height, title)" }, { "OPENED", g_opened, 0, 0, "OPENED()" }, { "SHOW", g_show, 0, 0, "SHOW()" }, { "FPS", g_fps, 1, 1, "FPS(pictures per second)" }, { "TITLE", g_title, 1, 1, "TITLE(text)" },
    { "WIDTH", g_width, 0, 0, "WIDTH()" }, { "HEIGHT", g_height, 0, 0, "HEIGHT()" }, { "CLS", g_cls, 0, 1, "CLS(colour)" }, { "PIXEL", g_pixel, 3, 3, "PIXEL(x, y, colour)" }, { "LINE", g_line, 5, 5, "LINE(x1, y1, x2, y2, colour)" },
    { "RECT", g_rect, 5, 5, "RECT(x, y, width, height, colour)" }, { "FRAME", g_frame, 5, 5, "FRAME(x, y, width, height, colour)" }, { "CIRCLE", g_circle, 4, 4, "CIRCLE(x, y, size, colour)" }, { "DISC", g_disc, 4, 4, "DISC(x, y, size, colour)" },
    { "TEXT", g_text, 4, 5, "TEXT(x, y, text, colour) or TEXT(x, y, text, colour, size)" }, { "GET", g_get, 2, 2, "GET(x, y)" }, { "SPRITE", g_sprite, 1, 1, "SPRITE(list of lines)" }, { "DRAW", g_draw, 3, 5, "DRAW(sprite, x, y, zoom, flip)" },
    { "TILES", g_tiles, 5, 5, "TILES(lines, map of sprites, x, y, size)" }, { "ICON", g_icon, 3, 4, "ICON(name, x, y, zoom)" }, { "PICTURE", g_picture, 3, 5, "PICTURE(file, x, y, width, height)" },
    { "KEYDOWN", g_keydown, 1, 1, "KEYDOWN(\"LEFT\")" }, { "KEY", g_key, 0, 0, "KEY()" }, { "TYPED", g_typed, 0, 0, "TYPED()" }, { "MOUSEX", g_mousex, 0, 0, "MOUSEX()" }, { "MOUSEY", g_mousey, 0, 0, "MOUSEY()" },
    { "MOUSEDOWN", g_mousedown, 0, 1, "MOUSEDOWN(button)" }, { "CLICKED", g_clicked, 0, 1, "CLICKED(button)" }, { "WHEEL", g_wheel, 0, 0, "WHEEL()" }, { "SLEEP", g_sleep, 1, 1, "SLEEP(milliseconds)" },
    { "BEEP", g_beep, 1, 3, "BEEP(pitch or note, milliseconds, volume)" }, { "TUNE", g_tune, 1, 2, "TUNE(\"C4 E4 G4\", milliseconds)" }, { "PLAY", g_play, 1, 1, "PLAY(sound or file)" },
    { "NOTIFY", d_notify, 1, 3, "NOTIFY(title, text, icon)" }, { "OPEN", d_open, 1, 1, "OPEN(app, file or website)" }, { "ASK", d_ask, 1, 3, "ASK(question, yes, no)" }, { "ASKTEXT", d_asktext, 1, 2, "ASKTEXT(question, start)" },
    { "ASKFILE", d_askfile, 0, 1, "ASKFILE(title)" }, { "WINDOWS", d_windows, 0, 0, "WINDOWS()" }, { "FOCUS", d_focus, 1, 1, "FOCUS(title)" }, { "CLOSE", d_close, 1, 1, "CLOSE(title)" }, { "PLACE", d_place, 5, 5, "PLACE(title, x, y, width, height)" },
    { "DESKTOP", d_desktop, 1, 1, "DESKTOP(number)" }, { "TYPE", d_type, 1, 1, "TYPE(text)" }, { "PRESS", d_press, 1, 1, "PRESS(\"ctrl+s\")" }, { "MOUSE", d_mouse, 2, 2, "MOUSE(x, y)" }, { "CLICK", d_click, 0, 1, "CLICK(button)" },
    { "SCREENWIDTH", d_screenw, 0, 0, "SCREENWIDTH()" }, { "SCREENHEIGHT", d_screenh, 0, 0, "SCREENHEIGHT()" }, { "SCREENSHOT", d_shot, 1, 1, "SCREENSHOT(file)" }, { "CLIPBOARD", d_clip, 0, 1, "CLIPBOARD() or CLIPBOARD(text)" },
    { "SETTING", d_setting, 1, 2, "SETTING(name) or SETTING(name, value)" }, { NULL, NULL, 0, 0, NULL } };
