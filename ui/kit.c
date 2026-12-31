/* The bigger building blocks: checkboxes, sliders, text fields, menus, questions and the file window. */
#include "z16.h"
#include <ctype.h>
#include <dirent.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <unistd.h>

int textf(int x, int y, int fg, const char *fmt, ...) {
    char b[1200];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    return text(x, y, b, fg, CLEAR);
}

int text_right(int right, int y, const char *s, int fg) { int x = right - ulen(s) * 8; text(x, y, s, fg, CLEAR); return x; }

void line(int x0, int y0, int x1, int y1, int c) {
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) {
        pset(x0, y0, c);
        if (x0 == x1 && y0 == y1) return;
        int t = 2 * e;
        if (t >= dy) { e += dy; x0 += sx; }
        if (t <= dx) { e += dx; y0 += sy; }
    }
}

/* Cuneiform: a wedge has a broad head and a thin tail. 0 upright, 1 lying, 2 slanted hook. */
void wedge(int x, int y, int k, int c) {
    if (k == 0) { rect(x, y, 5, 1, c); rect(x + 1, y + 1, 3, 1, c); rect(x + 2, y + 2, 1, 5, c); }
    else if (k == 1) { rect(x, y, 1, 5, c); rect(x + 1, y + 1, 1, 3, c); rect(x + 2, y + 2, 5, 1, c); }
    else { rect(x + 3, y, 1, 1, c); rect(x + 2, y + 1, 1, 1, c); rect(x, y + 2, 2, 2, c); rect(x + 2, y + 4, 1, 1, c); rect(x + 3, y + 5, 1, 1, c); }
}

void wedges(int x, int y, int w, int c, unsigned seed) {
    for (int end = x + w - 8; x < end;) {
        int k = rand_r(&seed) % 5;
        if (k < 2) { wedge(x, y, 0, c); x += 7; }
        else if (k == 2) { wedge(x, y, 1, c); x += 9; }
        else if (k == 3) { wedge(x, y + 1, 2, c); x += 6; }
        else x += 4;
    }
}

int hit2(int x, int y, int w, int h) { return ui && ui->type == EV_DOWN && ui->button == 3 && over(x, y, w, h); }
int bwidth(const char *s) { return ulen(s) * 8 + 18; }

int check(int x, int y, const char *label, int on) {
    int w = ulen(label) * 8 + 20, h = over(x, y - 2, w, 12);
    if (h) rect(x - 2, y - 2, w, 12, HBG);
    frame(x, y - 1, 10, 10, h ? HFG : BLUE);
    if (on) { line(x + 2, y + 4, x + 4, y + 6, h ? HFG : RED); line(x + 4, y + 6, x + 7, y + 1, h ? HFG : RED); line(x + 2, y + 5, x + 4, y + 7, h ? HFG : RED); }
    text(x + 15, y, label, h ? HFG : BLUE, CLEAR);
    return hit(x, y - 2, w, 12);
}

int tool(int *x, int y, const char *label, int col) { int at = *x; *x += bwidth(label) - 2; return button(at, y, label, WHITE, col); }

int leave_unsaved(Doc *d, const char *what) {
    char m[400];
    if (!d->dirty) return 1;
    snprintf(m, sizeof m, "%s has changes that are not saved yet.", what);
    int k = ask("Save?", "nisaba", m, "Save", "Throw away", "Go back");
    return k == 0 ? 0 : k == 1 ? 1 : -1;
}

int tabs(int x, int y, const char *const *n, int now) {
    int pick = now;
    for (int i = 0; n[i]; i++) {
        int w = ulen(n[i]) * 8 + 8, h = over(x, y, w, 12);
        rect(x, y, w, 12, h ? HBG : i == now ? BLUE : WHITE);
        text(x + 4, y + 2, n[i], h ? HFG : i == now ? WHITE : BLUE, CLEAR);
        if (hit(x, y, w, 12)) pick = i;
        x += w + 2;
    }
    if (ui && ui->type == EV_KEY && CTRL(ui) && (ui->key == XK_Tab || ui->key == XK_Next)) { pick = now + 1; if (!n[pick]) pick = 0; }
    return pick;
}

int vscroll(int x, int y, int h, int total, int page, int *off) {
    static int *held, grip;
    int lim = total - page, old = *off;
    if (*off > lim) *off = lim;
    if (*off < 0) *off = 0;
    if (lim <= 0) return old != *off;
    int th = h * page / total;
    if (th < 8) th = 8;
    int ty = y + (h - th) * *off / lim;
    if (hit(x, y, 8, h)) {
        if (ui_my < ty || ui_my >= ty + th) ty = ui_my - th / 2;
        held = off;
        grip = ui_my - ty;
    }
    if (held == off && ui) {
        if (ui->type == EV_UP) held = NULL;
        else if (h > th) *off = ((ui->y - grip - y) * lim + (h - th) / 2) / (h - th);
        if (*off > lim) *off = lim;
        if (*off < 0) *off = 0;
    }
    ty = y + (h - th) * *off / lim;
    for (int i = 0; i < h; i++) for (int j = 0; j < 8; j++) pset(x + j, y + i, (i + j) & 1 ? LGRAY : WHITE);
    rect(x, ty, 8, th, held == off || over(x, ty, 8, th) ? RED : BLUE);
    return old != *off;
}

int slider(int x, int y, int cells, int v, int max, int col) {
    static int hx = -1, hy;
    int w = cells * 8, out = -1;
    if (hit(x - 5, y - 2, w + 10, 12)) { hx = x; hy = y; }
    if (hx == x && hy == y && ui) {
        if (ui->type == EV_UP) hx = -1;
        else if (ui->type == EV_DOWN || ui->type == EV_MOVE) { out = ((ui->x - x) * max + w / 2) / w; out = out < 0 ? 0 : out > max ? max : out; v = out; }
    }
    for (int i = 0; i < 8; i++) for (int j = 0; j < w; j++) pset(x + j, y + i, (i + j) & 1 ? LGRAY : WHITE);
    rect(x, y, max ? w * v / max : 0, 8, col);
    rect(x + (max ? w * v / max : 0) - 1, y - 2, 3, 12, BLACK);
    return out;
}

/* ------------------------------------------------------------- one-line text */
void field_set(Field *f, const char *s) { snprintf(f->s, sizeof f->s, "%s", s); f->cur = strlen(f->s); f->all = 0; }

static int left_of(const char *s, int i) { if (i > 0) do i--; while (i > 0 && (s[i] & 0xC0) == 0x80); return i; }
static int right_of(const char *s, int i) { if (s[i]) do i++; while ((s[i] & 0xC0) == 0x80); return i; }

int field_key(Field *f, Ev *e) {
    int n = strlen(f->s), c = f->cur;
    if (e->type != EV_KEY) return 0;
    if (CTRL(e)) {
        if (e->key == XK_a) f->all = 1;
        else if (e->key == XK_c) clip_set(f->s);
        else if (e->key == XK_v) {
            char *t = clip_get();
            t[strcspn(t, "\r\n")] = 0;
            if (f->all) { f->s[0] = 0; f->cur = c = n = 0; f->all = 0; }
            int k = strlen(t);
            if (n + k < (int)sizeof f->s - 1) { memmove(f->s + c + k, f->s + c, n - c + 1); memcpy(f->s + c, t, k); f->cur += k; }
            free(t);
            return 1;
        } else if (e->key == XK_u) { field_set(f, ""); return 1; }
        return 0;
    }
    if (f->all && (e->text[0] || e->key == XK_BackSpace || e->key == XK_Delete)) {
        field_set(f, "");
        n = c = 0;
        if (!e->text[0]) return 1;
    }
    f->all = 0;
    if (e->key == XK_BackSpace) { if (!c) return 0; int l = left_of(f->s, c); memmove(f->s + l, f->s + c, n - c + 1); f->cur = l; return 1; }
    if (e->key == XK_Delete) { if (c >= n) return 0; int r = right_of(f->s, c); memmove(f->s + c, f->s + r, n - r + 1); return 1; }
    if (e->key == XK_Left) f->cur = left_of(f->s, c);
    else if (e->key == XK_Right) f->cur = right_of(f->s, c);
    else if (e->key == XK_Home) f->cur = 0;
    else if (e->key == XK_End) f->cur = n;
    else if (e->text[0]) {
        int k = strlen(e->text);
        if (n + k >= (int)sizeof f->s - 1) return 0;
        memmove(f->s + c + k, f->s + c, n - c + 1);
        memcpy(f->s + c, e->text, k);
        f->cur += k;
        return 1;
    }
    return 0;
}

void field_draw(Field *f, int x, int y, int w, int focus, int secret) {
    int cols = (w - 12) / 8, before = 0, from = 0, n = 0, k = 0;
    unsigned c[256];
    short at[256];
    uint8_t lev[256];
    for (const char *p = f->s; *p; k++) { if (p - f->s < f->cur) before = k + 1; utf8_next(&p); }
    if (before > cols - 1) from = before - cols + 1;
    const char *p = f->s;
    for (k = 0; *p && n < cols && n < 256; k++) { unsigned u = utf8_next(&p); if (k >= from) c[n++] = secret ? 0x2022 : u; }
    bidi(c, n, 0, at, lev);
    rect(x, y, w, 14, WHITE);
    frame(x, y, w, 14, focus ? RED : BLUE);
    if (f->all) rect(x + 5, y + 2, n * 8, 10, HBG);
    for (k = 0; k < n; k++) letter(x + 5 + at[k] * 8, y + 3, lev[k] & 1 ? mirror(c[k]) : c[k], f->all ? HFG : BLACK);
    if (focus && !f->all) rect(x + 5 + bidi_edge(at, lev, n, before - from) * 8, y + 2, 2, 10, RED);
}

/* ------------------------------------------------------------- clipboard */
void clip_set(const char *s) {
    FILE *p = popen("xclip -selection clipboard -i >/dev/null 2>&1", "w");
    if (!p) return;
    fwrite(s, 1, strlen(s), p);
    pclose(p);
}

char *clip_get(void) {
    static const char *const a[] = { "timeout", "1", "xclip", "-selection", "clipboard", "-o", NULL };
    char *b = malloc(1 << 20);
    if (run_wait(a, b, 1 << 20)) b[0] = 0;
    return b;
}

/* ------------------------------------------------------------- menus */
static int item_h(const Item *i) { return i->label[0] == '-' && !i->label[1] ? 5 : 12; }

static int popup_at(const Item *it, int x, int y, int depth) {
    int n = 0, w = 0, h = 12, see = conf_int("see-through", 1);
    for (; it[n].label; n++) {
        int l = ulen(it[n].label) * 8 + (it[n].sub ? 16 : 0) + (it[n].key ? ulen(it[n].key) * 8 + 16 : 0);
        if (l > w) w = l;
        h += item_h(&it[n]);
    }
    w += 24;
    int W = w + 4, H = h + 4, rw = DisplayWidth(zd, DefaultScreen(zd)) / zscale, rh = DisplayHeight(zd, DefaultScreen(zd)) / zscale;
    if (x + W > rw) x = depth ? x - w - W + 24 : rw - W;
    if (y + H > rh) y = rh - H;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    Win *was = zg, *v = z_open("popup", "Menu", x, y, W, H, Z_POPUP | Z_FIXED | Z_SEE);
    XMapRaised(zd, v->id);
    XSync(zd, False);
    z_grab(v);
    int sel = -1, out = -1;
    Ev e = { .type = EV_TICK };
    ui_mx = ui_my = -1;
    for (;;) {
        int go = -1;
        zg = v;
        ui = &e;
        for (int j = 0; j < H; j++)
            for (int i = 0; i < W; i++) {
                int in = i < w && j < h;
                v->px[j * W + i] = in ? ((((i + j) & 1) || (i & 1)) || !see ? WHITE : SEE) : (i >= 4 && j >= 4 && ((i + j) & 1)) ? PIC(BLACK) : SEE;
            }
        frame(0, 0, w, h, PURPLE);
        frame(2, 2, w - 4, h - 4, PURPLE);
        for (int i = 0, iy = 6; i < n; iy += item_h(&it[i]), i++) {
            if (item_h(&it[i]) == 5) { rect(5, iy + 2, w - 10, 1, PURPLE); continue; }
            int in = over(4, iy, w - 8, 12) && !it[i].off;
            if (e.type == EV_MOVE && in) sel = i;
            if ((e.type == EV_DOWN || e.type == EV_UP) && in && (e.type == EV_DOWN || sel == i)) { if (e.type == EV_DOWN || it[i].sub == NULL) go = i; }
            if (i == sel) rect(4, iy, w - 8, 12, HBG);
            else rect(9, iy + 1, ulen(it[i].label) * 8 + 5, 10, WHITE);
            int c = i == sel ? HFG : it[i].off ? LGRAY : BLUE;
            text(11, iy + 2, it[i].label, c, CLEAR);
            if (it[i].sub) text(w - 16, iy + 2, "►", c, CLEAR);
            if (it[i].key) text_right(w - 9, iy + 2, it[i].key, i == sel ? HFG : DGRAY);
        }
        z_present(v);
        if (e.type == EV_DOWN && go < 0 && !over(0, 0, w, h)) break;
        if (e.type == EV_KEY) {
            if (e.key == XK_Escape || e.key == XK_Super_L || (depth && e.key == XK_Left)) break;
            int d = e.key == XK_Down || e.key == XK_Tab ? 1 : e.key == XK_Up ? -1 : 0;
            if (d) for (int k = 0; k < n; k++) { sel = (sel + d + n) % n; if (item_h(&it[sel]) == 12 && !it[sel].off) break; }
            if (sel >= 0 && (e.key == XK_Return || e.key == XK_space || (e.key == XK_Right && it[sel].sub))) go = sel;
            if (d) { e.type = EV_TICK; continue; }
        }
        if (go >= 0 && it[go].sub) {
            int iy = 6;
            for (int i = 0; i < go; i++) iy += item_h(&it[i]);
            e.type = EV_TICK;
            sel = go;
            int k = popup_at(it[go].sub, x + w - 6, y + iy - 6, 1);
            if (k >= 0) { out = (go + 1) * 100 + k; break; }
            if (k == -2) break;
            z_grab(v);
            z_next(400, &e);
            continue;
        }
        if (go >= 0) { out = go; break; }
        z_next(1000, &e);
    }
    int outside = e.type == EV_DOWN && out < 0;
    XUngrabKeyboard(zd, CurrentTime);
    XUngrabPointer(zd, CurrentTime);
    z_close(v);
    XSync(zd, False);
    zg = was;
    ui = NULL;
    return out < 0 && depth && outside ? -2 : out;
}

int popup(const Item *it, int rx, int ry) { int k = popup_at(it, rx, ry, 0); return k < 0 ? -1 : k; }

int popup_here(const Item *it) {
    Window a, b;
    int rx, ry, x, y;
    unsigned m;
    XQueryPointer(zd, zroot, &a, &b, &rx, &ry, &x, &y, &m);
    return popup(it, rx / zscale + 1, ry / zscale + 1);
}

/* ------------------------------------------------------------- questions */
static int lines_of(const char *s, int cols, char out[][200], int max) {
    int n = 0;
    while (*s && n < max) {
        int k = 0, cut = -1, bytes = 0;
        const char *p = s;
        while (*p && *p != '\n' && k < cols) { if (*p == ' ') cut = p - s; utf8_next(&p); k++; }
        bytes = p - s;
        if (*p && *p != '\n' && *p != ' ' && cut > 0) bytes = cut;
        snprintf(out[n++], 200, "%.*s", bytes > 199 ? 199 : bytes, s);
        s += bytes;
        if (*s == ' ' || *s == '\n') s++;
    }
    return n;
}

int ask(const char *title, const char *ic, const char *msg, const char *b1, const char *b2, const char *b3) {
    char l[14][200];
    int n = lines_of(msg, 38, l, 14), W = 372, H = 24 + (n < 2 ? 2 : n) * 11 + 26, sel = 0, out = -1;
    const char *b[3] = { b1, b2, b3 };
    int nb = b3 ? 3 : b2 ? 2 : 1;
    if (!zd) z_init();
    Win *was = zg, *v = z_open("ask", title, (zlw - W) / 2, (zlh - H) / 2 - 10, W, H, Z_FIXED | Z_DIALOG);
    z_icon(v, ic);
    XMapRaised(zd, v->id);
    Ev e = { .type = EV_TICK };
    while (out == -1) {
        zg = v;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        icon_big(12, 12, ic, 2);
        for (int i = 0; i < n; i++) text(56, 14 + i * 11, l[i], BLUE, CLEAR);
        int x = W - 12;
        for (int i = nb - 1; i >= 0; i--) x -= bwidth(b[i]);
        for (int i = 0; i < nb; i++) {
            if (i == sel) frame(x - 2, H - 21, bwidth(b[i]) - 2, 17, RED);
            if (button(x, H - 19, b[i], WHITE, i == 0 ? BLUE : DGRAY)) out = i;
            x += bwidth(b[i]) + 2;
        }
        z_present(v);
        if (e.win == v || e.type == EV_TICK || e.type == EV_THEME) {
            if (e.type == EV_CLOSE) break;
            if (e.type == EV_KEY) {
                if (e.key == XK_Escape) break;
                if (e.key == XK_Right || e.key == XK_Tab) sel = (sel + 1) % nb;
                if (e.key == XK_Left) sel = (sel + nb - 1) % nb;
                if (e.key == XK_Return || e.key == XK_space) out = sel;
                e.type = EV_TICK;
                if (out == -1) continue;
            }
        }
        if (out == -1) z_next(1000, &e);
    }
    z_close(v);
    zg = was;
    ui = NULL;
    return out;
}

int ask_text(const char *title, const char *label, char *buf, int cap, int secret) {
    int W = 340, H = 66, out = -1;
    Field f;
    if (!zd) z_init();
    field_set(&f, buf);
    f.all = buf[0] != 0;
    Win *was = zg, *v = z_open("ask", title, (zlw - W) / 2, (zlh - H) / 2 - 20, W, H, Z_FIXED | Z_DIALOG);
    XMapRaised(zd, v->id);
    Ev e = { .type = EV_TICK };
    while (out == -1) {
        zg = v;
        ui = &e;
        if (e.type == EV_KEY && e.win == v) { field_key(&f, &e); if (e.key == XK_Return) out = 1; if (e.key == XK_Escape) out = 0; }
        rect(0, 0, W, H, WHITE);
        text(12, 8, label, BLUE, CLEAR);
        field_draw(&f, 12, 20, W - 24, 1, secret);
        if (button(W - 12 - bwidth("OK") - bwidth("Cancel"), 42, "OK", WHITE, GREEN)) out = 1;
        if (button(W - 12 - bwidth("Cancel") + 6, 42, "Cancel", WHITE, DGRAY)) out = 0;
        z_present(v);
        if (e.type == EV_CLOSE && e.win == v) out = 0;
        if (out == -1) z_next(1000, &e);
    }
    if (out == 1) snprintf(buf, cap, "%s", f.s);
    z_close(v);
    zg = was;
    ui = NULL;
    return out == 1;
}

int ask_list(const char *title, const char *lines, char *code, int cap) {
    enum { W = 330, H = 230, ROWS = 14 };
    char *t = strdup(lines), **l = NULL, *ctx;
    int n = 0, sel = 0, off = 0, out = -1;
    for (char *p = strtok_r(t, "\n", &ctx); p; p = strtok_r(NULL, "\n", &ctx)) { if (n % 256 == 0) l = realloc(l, sizeof *l * (n + 256)); l[n++] = p; }
    int *in = malloc(sizeof *in * (n + 1));
    for (int i = 0; i < n; i++) { char *c = strchr(l[i], '\t'); if (c && code[0] && (int)strlen(code) == c - l[i] && !strncmp(l[i], code, c - l[i])) sel = i; }
    off = sel > ROWS / 2 ? sel - ROWS / 2 : 0;
    Field f;
    field_set(&f, "");
    if (!zd) z_init();
    Win *was = zg, *v = z_open("ask", title, (zlw - W) / 2, (zlh - H) / 2 - 10, W, H, Z_FIXED | Z_DIALOG);
    XMapRaised(zd, v->id);
    Ev e = { .type = EV_TICK };
    while (out == -1) {
        int k = 0, go = 0;
        zg = v;
        ui = &e;
        if (e.type == EV_KEY && e.win == v && field_key(&f, &e)) sel = off = 0;
        for (int i = 0; i < n; i++) { char *c = strchr(l[i], '\t'); if (!f.s[0] || strcasestr(c ? c + 1 : l[i], f.s)) in[k++] = i; }
        if (e.type == EV_KEY && e.win == v) {
            if (e.key == XK_Down) sel++;
            if (e.key == XK_Up) sel--;
            if (e.key == XK_Next) sel += ROWS;
            if (e.key == XK_Prior) sel -= ROWS;
            if (e.key == XK_Escape) out = 0;
            if (e.key == XK_Return && k) go = 1;
        }
        sel = sel >= k ? k - 1 : sel; sel = sel < 0 ? 0 : sel;
        if (e.type == EV_KEY) { if (sel < off) off = sel; if (sel >= off + ROWS) off = sel - ROWS + 1; }
        if (e.type == EV_WHEEL) off -= e.button * 3;
        rect(0, 0, W, H, WHITE);
        text(8, 9, "Find:", DGRAY, CLEAR);
        field_draw(&f, 52, 6, W - 60, 1, 0);
        vscroll(W - 16, 26, ROWS * 13, k, ROWS, &off);
        for (int i = 0; i < ROWS && off + i < k; i++) {
            int y = 26 + i * 13, m = off + i;
            char *c = strchr(l[in[m]], '\t');
            if (hit(6, y, W - 26, 13)) { sel = m; go = dblclick(); }
            if (m == sel) rect(6, y, W - 26, 13, HBG);
            textn(12, y + 3, c ? c + 1 : l[in[m]], (W - 40) / 8, m == sel ? HFG : BLUE, CLEAR);
        }
        if (!k) text(12, 30, "Nothing with that name.", DGRAY, CLEAR);
        if (button(W - 12 - bwidth("Choose") - bwidth("Cancel"), H - 17, "Choose", WHITE, k ? GREEN : LGRAY) && k) go = 1;
        if (button(W - 6 - bwidth("Cancel"), H - 17, "Cancel", WHITE, DGRAY)) out = 0;
        z_present(v);
        if (e.type == EV_CLOSE && e.win == v) out = 0;
        if (go) { char *c = strchr(l[in[sel]], '\t'); snprintf(code, cap, "%.*s", c ? (int)(c - l[in[sel]]) : (int)strlen(l[in[sel]]), l[in[sel]]); out = 1; }
        if (out == -1) { if (e.type == EV_DOWN || e.type == EV_KEY) { e.type = EV_TICK; continue; } z_next(1000, &e); }
    }
    z_close(v);
    zg = was;
    ui = NULL;
    free(in); free(l); free(t);
    return out;
}

/* ------------------------------------------------------------- choosing a file */
typedef struct { char name[256]; int dir; off_t size; } Entry;
static int by_kind(const void *a, const void *b) {
    const Entry *x = a, *y = b;
    return x->dir != y->dir ? y->dir - x->dir : strcasecmp(x->name, y->name);
}

static int ext_ok(const char *name, const char *exts) {
    if (!exts[0]) return 1;
    const char *d = strrchr(name, '.');
    char low[24] = "";
    if (!d || strlen(d) > 20) return 0;
    for (int i = 0; d[i]; i++) low[i] = tolower((unsigned char)d[i]), low[i + 1] = 0;
    const char *p = strstr(exts, low);
    return p && (p[strlen(low)] == '.' || !p[strlen(low)]);
}

int ask_file(const char *title, char *path, int cap, int save, const char *exts) {
    enum { W = 420, H = 250, ROWS = 14, LX = 96 };
    static const char *const places[][2] = { { "Home", "" }, { "Desktop", "/Desktop" }, { "Documents", "/Documents" }, { "Downloads", "/Downloads" },
                                             { "Music", "/Music" }, { "Pictures", "/Pictures" }, { "Videos", "/Videos" }, { "USB", "/USB" } };
    char dir[1024];
    static Entry *ent;
    int n = 0, sel = -1, off = 0, out = -1, load = 1, want_dir = exts[0] == '/';
    Field f;
    if (!zd) z_init();
    if (!ent) ent = malloc(sizeof *ent * 4000);
    snprintf(dir, sizeof dir, "%s", path[0] ? path : home_dir());
    struct stat st;
    field_set(&f, "");
    if (stat(dir, &st) || !S_ISDIR(st.st_mode)) {
        char *s = strrchr(dir, '/');
        if (s) { field_set(&f, s + 1); *s = 0; if (!dir[0]) strcpy(dir, "/"); }
        if (stat(dir, &st)) snprintf(dir, sizeof dir, "%s", home_dir());
    }
    Win *was = zg, *v = z_open("ask", title, (zlw - W) / 2, (zlh - H) / 2 - 10, W, H, Z_FIXED | Z_DIALOG);
    z_icon(v, "scribe");
    XMapRaised(zd, v->id);
    Ev e = { .type = EV_TICK };
    while (out == -1) {
        if (load) {
            n = 0;
            DIR *d = opendir(dir);
            struct dirent *de;
            while (d && (de = readdir(d)) && n < 4000) {
                if (de->d_name[0] == '.') continue;
                char p[1400];
                snprintf(p, sizeof p, "%s/%s", dir, de->d_name);
                if (stat(p, &st)) continue;
                int isd = S_ISDIR(st.st_mode);
                if (!isd && (want_dir || !ext_ok(de->d_name, exts))) continue;
                snprintf(ent[n].name, 256, "%s", de->d_name);
                ent[n].dir = isd;
                ent[n++].size = st.st_size;
            }
            if (d) closedir(d);
            qsort(ent, n, sizeof *ent, by_kind);
            sel = -1;
            off = load = 0;
        }
        int go = 0, enter = -1;
        zg = v;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        for (int i = 0; i < 8; i++) {
            char p[600];
            snprintf(p, sizeof p, "%s%s", home_dir(), places[i][1]);
            if (stat(p, &st)) continue;
            int y = 26 + i * 14, h = over(4, y, LX - 10, 13), on = !strcmp(p, dir);
            if (h || on) rect(4, y, LX - 10, 13, h ? HBG : LGRAY);
            text(9, y + 3, places[i][0], h ? HFG : BLUE, CLEAR);
            if (hit(4, y, LX - 10, 13)) { snprintf(dir, sizeof dir, "%s", p); load = 1; }
        }
        if (button(8, 6, "Up", WHITE, BLUE)) enter = -2;
        const char *shown = strncmp(dir, home_dir(), strlen(home_dir())) ? dir : dir + strlen(home_dir());
        char at[700];
        snprintf(at, sizeof at, "%s%s", shown == dir ? "C:" : "C:/Home", shown);
        textn(44, 9, at, (W - 60) / 8, DGRAY, CLEAR);
        frame(LX - 2, 24, W - LX - 4, ROWS * 13 + 4, BLUE);
        if (e.type == EV_WHEEL) off -= e.button * 3;
        for (int i = 0; i < ROWS && off + i < n; i++) {
            Entry *t = &ent[off + i];
            int y = 26 + i * 13, k = off + i;
            if (k == sel) rect(LX, y, W - LX - 18, 13, HBG);
            text(LX + 4, y + 3, t->dir ? "■" : " ", k == sel ? HFG : BROWN, CLEAR);
            textn(LX + 16, y + 3, t->name, 29, k == sel ? HFG : t->dir ? RED : BLUE, CLEAR);
            if (hit(LX, y, W - LX - 18, 13)) {
                sel = k;
                if (!t->dir) field_set(&f, t->name);
                if (dblclick()) { if (t->dir) enter = k; else go = 1; }
            }
        }
        if (!n) text(LX + 8, 32, want_dir ? "No folders in here." : "Nothing here.", DGRAY, CLEAR);
        vscroll(W - 16, 26, ROWS * 13, n, ROWS, &off);
        int y = H - 34;
        if (!want_dir) { text(8, y + 3, save ? "Save as:" : "File:", DGRAY, CLEAR); field_draw(&f, LX - 2, y, W - LX - 4, 1, 0); }
        if (save && button(8, H - 16, "New folder", WHITE, PURPLE)) {
            char nm[200] = "";
            if (ask_text("New folder", "Name:", nm, sizeof nm, 0) && nm[0] && !strchr(nm, '/')) {
                char p[1400];
                snprintf(p, sizeof p, "%s/%s", dir, nm);
                if (!mkdir(p, 0755)) snprintf(dir, sizeof dir, "%s", p);
                load = 1;
            }
            e.type = EV_TICK;
            continue;
        }
        const char *ok = want_dir ? "Choose this folder" : save ? "Save" : "Open";
        if (button(W - 12 - bwidth(ok) - bwidth("Cancel") + 4, H - 16, ok, WHITE, GREEN)) go = 1;
        if (button(W - 8 - bwidth("Cancel") + 6, H - 16, "Cancel", WHITE, DGRAY)) out = 0;
        z_present(v);
        if (e.type == EV_CLOSE && e.win == v) out = 0;
        if (e.type == EV_KEY && e.win == v) {
            if (e.key == XK_Escape) out = 0;
            else if (e.key == XK_Return) { if (sel >= 0 && ent[sel].dir && !f.s[0]) enter = sel; else go = 1; }
            else if (e.key == XK_Down || e.key == XK_Up) {
                sel += e.key == XK_Down ? 1 : -1;
                if (sel >= n) sel = n - 1;
                if (sel < 0) sel = 0;
                if (sel < off) off = sel;
                if (sel >= off + ROWS) off = sel - ROWS + 1;
                if (n) field_set(&f, ent[sel].dir ? "" : ent[sel].name);
            } else if (e.key == XK_BackSpace && !f.s[0]) enter = -2;
            else field_key(&f, &e);
        }
        if (enter == -2) { char *s = strrchr(dir, '/'); if (s && s != dir) *s = 0; else strcpy(dir, "/"); load = 1; }
        else if (enter >= 0) { if (strcmp(dir, "/")) strcat(dir, "/"); strncat(dir, ent[enter].name, sizeof dir - strlen(dir) - 1); load = 1; }
        if (go && want_dir) { snprintf(path, cap, "%s", dir); out = 1; }
        else if (go && f.s[0]) {
            char p[1700];
            if (f.s[0] == '/') snprintf(p, sizeof p, "%s", f.s); else snprintf(p, sizeof p, "%s/%s", strcmp(dir, "/") ? dir : "", f.s);
            if (save && !strrchr(f.s, '.') && exts[0]) { const char *x = strchr(exts + 1, '.'); strncat(p, exts, x ? (size_t)(x - exts) : strlen(exts)); }
            if (!stat(p, &st) && S_ISDIR(st.st_mode)) { snprintf(dir, sizeof dir, "%s", p); field_set(&f, ""); load = 1; }
            else if (!save && access(p, R_OK)) { ask(title, "scribe", "There is no file with that name here.", "OK", NULL, NULL); e.type = EV_TICK; continue; }
            else if (save && !access(p, F_OK) && ask(title, "scribe", "A file with that name is already there. Replace it?", "Replace", "Cancel", NULL) != 0) { e.type = EV_TICK; continue; }
            else { snprintf(path, cap, "%s", p); out = 1; }
        }
        if (load) { e.type = EV_TICK; continue; }
        if (e.type == EV_KEY || e.type == EV_DOWN) { e.type = EV_TICK; if (out == -1) continue; }
        if (out == -1) z_next(1000, &e);
    }
    z_close(v);
    zg = was;
    ui = NULL;
    return out;
}

/* ------------------------------------------------------------- small helpers */
int sh_out(char *out, int cap, const char *fmt, ...) {
    char c[4096];
    va_list a;
    va_start(a, fmt);
    vsnprintf(c, sizeof c, fmt, a);
    va_end(a);
    const char *av[] = { "sh", "-c", c, NULL };
    return run_wait(av, out, cap);
}

char *quote(const char *s) {
    char *o = malloc(strlen(s) * 4 + 3), *p = o;
    *p++ = '\'';
    for (; *s; s++) if (*s == '\'') { memcpy(p, "'\\''", 4); p += 4; } else *p++ = *s;
    *p++ = '\'';
    *p = 0;
    return o;
}

static void launch_with(const char *cmd, const char *arg) {
    char *q = quote(arg), *c = malloc(strlen(q) + strlen(cmd) + 8);
    sprintf(c, "%s %s", cmd, q);
    launch(c);
    free(c);
    free(q);
}

void open_path(const char *p) { launch_with("open-file", p); }
void play_sound(const char *name) { launch_with("zsound", name); }

void notify(const char *title, const char *msg, const char *ic) {
    char *a = quote(title), *b = quote(msg), *c = quote(ic ? ic : "logo"), *o = malloc(strlen(a) + strlen(b) + strlen(c) + 20);
    sprintf(o, "zigui say %s %s %s", a, b, c);
    launch(o);
    free(o); free(a); free(b); free(c);
}

char *conf_path(const char *name, char *b, int cap) {
    snprintf(b, cap, "%s/.config", home_dir());
    mkdir(b, 0755);
    snprintf(b, cap, "%s/.config/ziggurat", home_dir());
    mkdir(b, 0755);
    snprintf(b, cap, "%s/.config/ziggurat/%s", home_dir(), name);
    return b;
}

const char *size_text(double n, char *b) {
    static const char *const u[] = { "B", "KB", "MB", "GB", "TB" };
    int i = 0;
    while (n >= 1000 && i < 4) { n /= 1024; i++; }
    sprintf(b, i && n < 10 ? "%.1f %s" : "%.0f %s", n, u[i]);
    return b;
}

int conf_main(int argc, char **argv) {          /* zigui conf get name [default] | set name value */
    if (argc >= 3 && !strcmp(argv[1], "get")) { char *v = conf_get(argv[2], argc > 3 ? argv[3] : ""); puts(v); return 0; }
    if (argc >= 4 && !strcmp(argv[1], "set")) {
        conf_set(argv[2], argv[3]);
        if (getenv("DISPLAY")) { z_init(); if (!strcmp(argv[2], "theme")) theme_set(argv[3]); else settings_changed(); }
        return 0;
    }
    fprintf(stderr, "usage: zigui conf get <name> [default]\n       zigui conf set <name> <value>\n");
    return 2;
}
