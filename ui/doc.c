/* The text editor used by Nisaba and Ziggurat Studio: wrapped lines, selection, undo, find. */
#include "z16.h"
#include <ctype.h>

static int is_cont(char c) { return (c & 0xC0) == 0x80; }
static int back1(const char *s, int i) { if (i > 0) do i--; while (i > 0 && is_cont(s[i])); return i; }
static int fwd1(const char *s, int i) { if (s[i]) do i++; while (is_cont(s[i])); return i; }

static void room(Doc *d, int n) {
    if (n <= d->cap) return;
    d->cap = n * 2 + 64;
    d->ln = realloc(d->ln, sizeof *d->ln * d->cap);
}

static void set_lines(Doc *d, const char *t) {
    for (int i = 0; i < d->n; i++) free(d->ln[i]);
    d->n = 0;
    for (;;) {
        const char *e = strchr(t, '\n');
        size_t k = e ? (size_t)(e - t) : strlen(t);
        room(d, d->n + 1);
        char *l = malloc(k * 4 + 1), *o = l;
        for (size_t i = 0; i < k; i++) if (t[i] == '\t') { memcpy(o, "    ", 4); o += 4; } else if (t[i] != '\r') *o++ = t[i];
        *o = 0;
        d->ln[d->n++] = realloc(l, o - l + 1);
        if (!e) break;
        t = e + 1;
    }
}

void doc_new(Doc *d) { memset(d, 0, sizeof *d); d->mark = -1; d->wantx = -1; set_lines(d, ""); }

char *doc_text(const Doc *d) {
    size_t n = 1;
    for (int i = 0; i < d->n; i++) n += strlen(d->ln[i]) + 1;
    char *t = malloc(n), *o = t;
    for (int i = 0; i < d->n; i++) { o = stpcpy(o, d->ln[i]); if (i < d->n - 1) *o++ = '\n'; }
    *o = 0;
    return t;
}

static void clear_undo(Doc *d) {
    for (int i = 0; i < d->nundo; i++) free(d->undo[i].t);
    d->nundo = d->uat = 0;
}

void doc_set(Doc *d, const char *t) {
    set_lines(d, t);
    clear_undo(d);
    d->cx = d->cy = d->ax = d->ay = d->top = d->tops = d->dirty = d->typing = 0;
    d->mark = -1;
}

int doc_load(Doc *d, const char *p) {
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    size_t cap = 65536, n = 0, r;
    char *b = malloc(cap + 1);
    while ((r = fread(b + n, 1, cap - n, f)) > 0) { n += r; if (n == cap) { if (cap > 60000000) break; b = realloc(b, (cap *= 2) + 1); } }
    fclose(f);
    for (size_t i = 0; i < n; i++) if (!b[i]) b[i] = ' ';
    b[n] = 0;
    if (n && b[n - 1] == '\n') b[n - 1] = 0;
    doc_set(d, b);
    free(b);
    return 1;
}

int doc_save(Doc *d, const char *p) {
    char t[1200];
    snprintf(t, sizeof t, "%s.saving", p);
    FILE *f = fopen(t, "wb");
    int direct = !f;                                    /* folder is not ours, but the file may be */
    if (!f && !(f = fopen(p, "wb"))) return 0;
    for (int i = 0; i < d->n; i++) fprintf(f, "%s\n", d->ln[i]);
    int bad = ferror(f);
    if (fclose(f) || bad) { if (!direct) remove(t); return 0; }
    if (!direct) {
        char *a = quote(t), *b = quote(p), o[200];
        int k = sh_out(o, sizeof o, "chmod --reference=%s %s 2>/dev/null; mv -f %s \"$(readlink -f %s)\"", b, a, a, b);
        free(a); free(b);
        if (k) { remove(t); return 0; }
    }
    d->dirty = 0;
    return 1;
}

/* Undo keeps whole copies: simple, and plenty fast for notes and programs. */
static void remember(Doc *d, int typing) {
    if (typing && d->typing == typing && d->uat == d->nundo && d->nundo) return;
    d->typing = typing;
    while (d->nundo > d->uat) free(d->undo[--d->nundo].t);
    if (d->nundo == 80) { free(d->undo[0].t); memmove(d->undo, d->undo + 1, sizeof d->undo[0] * 79); d->nundo--; }
    d->undo[d->nundo].t = doc_text(d);
    d->undo[d->nundo].cx = d->cx;
    d->undo[d->nundo].cy = d->cy;
    d->uat = ++d->nundo;
}

static void step_undo(Doc *d, int back) {
    if (back ? d->uat == 0 : d->uat + 1 >= d->nundo) return;
    if (back && d->uat == d->nundo) {                   /* so that redo can come back here */
        int at = d->uat;
        d->typing = 0;
        remember(d, 0);
        d->uat = at;
    }
    int k = back ? --d->uat : ++d->uat;
    set_lines(d, d->undo[k].t);
    d->cx = d->ax = d->undo[k].cx;
    d->cy = d->ay = d->undo[k].cy;
    if (d->cy >= d->n) d->cy = d->ay = d->n - 1;
    d->dirty = 1;
    d->typing = 0;
}

static int has_sel(const Doc *d) { return d->cx != d->ax || d->cy != d->ay; }

static void order(const Doc *d, int *y0, int *x0, int *y1, int *x1) {
    int fwd = d->ay < d->cy || (d->ay == d->cy && d->ax <= d->cx);
    *y0 = fwd ? d->ay : d->cy; *x0 = fwd ? d->ax : d->cx;
    *y1 = fwd ? d->cy : d->ay; *x1 = fwd ? d->cx : d->ax;
}

char *doc_selection(const Doc *d) {
    int y0, x0, y1, x1;
    order(d, &y0, &x0, &y1, &x1);
    if (y0 == y1) return strndup(d->ln[y0] + x0, x1 - x0);
    size_t n = x1 + 1;
    for (int i = y0; i < y1; i++) n += strlen(d->ln[i]) + 1;
    char *t = malloc(n), *o = stpcpy(stpcpy(t, d->ln[y0] + x0), "\n");
    for (int i = y0 + 1; i < y1; i++) o = stpcpy(stpcpy(o, d->ln[i]), "\n");
    memcpy(o, d->ln[y1], x1);
    o[x1] = 0;
    return t;
}

static void cut_sel(Doc *d) {
    int y0, x0, y1, x1;
    order(d, &y0, &x0, &y1, &x1);
    char *j = malloc(x0 + strlen(d->ln[y1] + x1) + 1);
    memcpy(j, d->ln[y0], x0);
    strcpy(j + x0, d->ln[y1] + x1);
    for (int i = y0; i <= y1; i++) free(d->ln[i]);
    d->ln[y0] = j;
    memmove(d->ln + y0 + 1, d->ln + y1 + 1, sizeof *d->ln * (d->n - y1 - 1));
    d->n -= y1 - y0;
    d->cx = d->ax = x0;
    d->cy = d->ay = y0;
}

static void put(Doc *d, const char *s) {
    if (has_sel(d)) cut_sel(d);
    char *l = d->ln[d->cy], *tail = strdup(l + d->cx);
    l[d->cx] = 0;
    for (;;) {
        const char *e = strchr(s, '\n');
        size_t k = e ? (size_t)(e - s) : strlen(s), have = strlen(d->ln[d->cy]), extra = 0;
        for (size_t i = 0; i < k; i++) if (s[i] == '\t') extra += 3;
        l = d->ln[d->cy] = realloc(d->ln[d->cy], have + k + extra + 1);
        char *o = l + have;
        for (size_t i = 0; i < k; i++) if (s[i] == '\t') { memcpy(o, "    ", 4); o += 4; } else if (s[i] != '\r') *o++ = s[i];
        *o = 0;
        d->cx = o - l;
        if (!e) break;
        room(d, d->n + 1);
        memmove(d->ln + d->cy + 2, d->ln + d->cy + 1, sizeof *d->ln * (d->n - d->cy - 1));
        d->ln[++d->cy] = strdup("");
        d->n++;
        s = e + 1;
    }
    l = d->ln[d->cy] = realloc(d->ln[d->cy], strlen(d->ln[d->cy]) + strlen(tail) + 1);
    strcat(l, tail);
    free(tail);
    d->ax = d->cx;
    d->ay = d->cy;
    d->dirty = 1;
    d->mark = -1;
}

void doc_insert(Doc *d, const char *s) { remember(d, 0); put(d, s); }

void doc_goto(Doc *d, int y, int x) {
    d->cy = d->ay = y < 0 ? 0 : y >= d->n ? d->n - 1 : y;
    int l = strlen(d->ln[d->cy]);
    d->cx = d->ax = x < 0 ? 0 : x > l ? l : x;
    d->top = d->cy - d->rows / 2;
    if (d->top < 0) d->top = 0;
    d->tops = 0;
}

/* Where the piece of a line that starts at byte i ends, when it has to fit in the window. */
static int piece(const Doc *d, const char *s, int i) {
    if (!d->wrap || !d->cols) return strlen(s);
    int k = 0, cut = -1, j = i;
    while (s[j] && k < d->cols) { if (s[j] == ' ') cut = j + 1; j = fwd1(s, j); k++; }
    if (!s[j]) return j;
    return cut > i ? cut : j;
}

static int pieces(const Doc *d, const char *s) {
    int n = 0, i = 0;
    do { i = piece(d, s, i); n++; } while (s[i]);
    return n;
}

static int columns(const char *s, int a, int b) { int n = 0; while (a < b && s[a]) { a = fwd1(s, a); n++; } return n; }
static int at_column(const char *s, int a, int b, int col) { while (col-- > 0 && a < b && s[a]) a = fwd1(s, a); return a > b ? b : a; }

/* piece number and start of the piece the cursor is in */
static int cursor_piece(const Doc *d, int *start) {
    const char *s = d->ln[d->cy];
    int i = 0, n = 0;
    for (;;) {
        int e = piece(d, s, i);
        if (d->cx < e || !s[e]) { *start = i; return n; }
        i = e;
        n++;
    }
}

/* ------------------------------------------------------------- where letters stand
 * A line is kept in the order of typing. On the screen Hebrew runs the other way, so each piece of a line is laid out first. */
static struct { int n, dir, shift, plain, from[BIDI_MAX + 1]; short at[BIDI_MAX]; uint8_t lev[BIDI_MAX]; } lay;

/* 1 if a line starts on the right. A line without letters follows the one above it. Programs always start on the left. */
static int line_dir(const Doc *d, int y) {
    if (d->paint || !d->wrap) return 0;
    for (int i = y; i >= 0 && i > y - 30; i--) {
        unsigned c[120];
        int n = 0;
        for (const char *p = d->ln[i]; *p && n < 120; ) c[n++] = utf8_next(&p);
        int k = bidi_dir(c, n);
        if (k >= 0) return k;
    }
    return 0;
}

static void lay_out(const Doc *d, int y, int a, int e) {
    static unsigned c[BIDI_MAX];
    const char *s = d->ln[y];
    int n = 0, i = a;
    for (; i < e && s[i] && n < BIDI_MAX; i = fwd1(s, i)) { const char *p = s + i; lay.from[n] = i; c[n++] = utf8_next(&p); }
    lay.from[n] = i;
    lay.n = n;
    lay.plain = i < e && s[i];                          /* far too long for this, so it stays as it is */
    lay.dir = line_dir(d, y);
    lay.shift = lay.dir && n < d->cols ? d->cols - n : 0;
    if (!lay.plain) bidi(c, n, lay.dir, lay.at, lay.lev);
}

/* the column of the cursor when it stands at byte cx of this piece */
static int caret(const Doc *d, int y, int a, int e, int cx) {
    int j = 0;
    lay_out(d, y, a, e);
    if (lay.plain) return columns(d->ln[y], a, cx);
    if (!lay.n) return lay.dir ? d->cols : 0;
    while (j < lay.n && lay.from[j] < cx) j++;
    return lay.shift + bidi_edge(lay.at, lay.lev, lay.n, j);
}

/* the byte of this piece that is nearest to a spot, px dots from the left */
static int nearest(const Doc *d, int y, int a, int e, int px) {
    const char *s = d->ln[y];
    int last = s[e] ? back1(s, e) : e, k = 0;
    lay_out(d, y, a, e);
    if (px < 0) px = 0;
    if (lay.plain) return at_column(s, a, last, (px + 3) / 8);
    if (!lay.n) return a;
    int c = px / 8 - lay.shift, right = px % 8 > 4;
    if (c < 0) { c = 0; right = 0; }
    if (c >= lay.n) { c = lay.n - 1; right = 1; }
    while (lay.at[k] != c) k++;
    k = lay.from[k + (right != (lay.lev[k] & 1))];
    return k > last ? last : k;
}

static int side_scroll(const Doc *d) {
    if (d->wrap) return 0;
    int c = caret(d, d->cy, 0, strlen(d->ln[d->cy]), d->cx);
    return c >= d->cols - 1 ? c - d->cols + 2 : 0;
}

static void show_cursor(Doc *d) {
    int st, p = cursor_piece(d, &st);
    if (d->cy < d->top || (d->cy == d->top && p < d->tops)) { d->top = d->cy; d->tops = p; return; }
    int rows = p - (d->cy == d->top ? d->tops : 0);
    for (int i = d->cy - 1; i >= d->top && rows <= d->rows * 2; i--) rows += pieces(d, d->ln[i]) - (i == d->top ? d->tops : 0);
    if (d->cy - d->top > d->rows * 2) { d->top = d->cy; d->tops = 0; rows = 0; for (int k = 0; k < d->rows - 1 && d->top > 0; k++) d->top--; show_cursor(d); return; }
    while (rows >= d->rows) {
        if (++d->tops >= pieces(d, d->ln[d->top])) { d->tops = 0; d->top++; }
        rows--;
    }
}

static void scroll(Doc *d, int by) {
    for (; by > 0; by--) {
        if (d->top == d->n - 1 && d->tops >= pieces(d, d->ln[d->top]) - 1) break;
        if (++d->tops >= pieces(d, d->ln[d->top])) { d->tops = 0; d->top++; }
    }
    for (; by < 0 && (d->top || d->tops); by++)
        if (--d->tops < 0) { d->top--; d->tops = pieces(d, d->ln[d->top]) - 1; }
}

static void up_down(Doc *d, int dir) {
    int st, p = cursor_piece(d, &st), y = d->cy;
    if (d->wantx < 0) d->wantx = caret(d, y, st, piece(d, d->ln[y], st), d->cx);
    p += dir;
    if (p < 0) { if (y == 0) { d->cx = 0; return; } y--; p = pieces(d, d->ln[y]) - 1; }
    else if (p >= pieces(d, d->ln[y])) { if (y == d->n - 1) { d->cx = strlen(d->ln[y]); return; } y++; p = 0; }
    int i = 0;
    while (p--) i = piece(d, d->ln[y], i);
    int e = piece(d, d->ln[y], i);
    d->cy = y;
    d->cx = nearest(d, y, i, e, d->wantx * 8);
}

static int word_left(const char *s, int i) {
    while (i > 0 && !isalnum((unsigned char)s[i - 1]) && !(s[i - 1] & 0x80)) i--;
    while (i > 0 && (isalnum((unsigned char)s[i - 1]) || s[i - 1] == '_' || (s[i - 1] & 0x80))) i--;
    return i;
}
static int word_right(const char *s, int i) {
    while (s[i] && (isalnum((unsigned char)s[i]) || s[i] == '_' || (s[i] & 0x80))) i++;
    while (s[i] && !isalnum((unsigned char)s[i]) && !(s[i] & 0x80)) i++;
    return i;
}

int doc_find(Doc *d, const char *what, int back) {
    if (!*what) return 0;
    int y = d->cy, x = back ? (d->ay == d->cy && d->ax < d->cx ? d->ax : d->cx) : d->cx, l = strlen(what);
    for (int k = 0; k <= d->n; k++) {
        const char *s = d->ln[y], *hit = NULL;
        if (!back) hit = (int)strlen(s) >= x ? strcasestr(s + x, what) : NULL;
        else for (const char *p = s; (p = strcasestr(p, what)) && (p - s < x); p++) hit = p;
        if (hit) {
            doc_goto(d, y, hit - s);
            d->cx += l;
            return 1;
        }
        y = back ? (y + d->n - 1) % d->n : (y + 1) % d->n;
        x = back ? 1 << 30 : 0;
    }
    return 0;
}

static void spot(Doc *d, int mx, int my, int *oy, int *ox) {
    int row = my < d->by ? 0 : (my - d->by) / 10, y = d->top, p = d->tops;
    while (row-- > 0) if (++p >= pieces(d, d->ln[y])) { if (y == d->n - 1) { p--; break; } p = 0; y++; }
    const char *s = d->ln[y];
    int i = 0;
    while (p--) i = piece(d, s, i);
    int side = side_scroll(d) * 8;
    *oy = y;
    *ox = nearest(d, y, i, piece(d, s, i), mx < d->bx ? side : mx - d->bx + side);
}

int doc_event(Doc *d, Ev *e, int x, int y, int w, int h) {
    int keep = 0;
    if (e->type == EV_WHEEL && over(x, y, w, h)) { scroll(d, -e->button * 3); return 1; }
    if (e->type == EV_DOWN && e->button == 1 && over(x, y, w - 10, h)) {
        spot(d, e->x, e->y, &d->cy, &d->cx);
        if (!SHIFT(e)) { d->ax = d->cx; d->ay = d->cy; }
        if (dblclick()) {
            const char *s = d->ln[d->cy];
            d->ax = d->cx;
            while (d->ax > 0 && (isalnum((unsigned char)s[d->ax - 1]) || s[d->ax - 1] == '_' || (s[d->ax - 1] & 0x80))) d->ax--;
            while (isalnum((unsigned char)s[d->cx]) || s[d->cx] == '_' || (s[d->cx] & 0x80)) d->cx++;
        } else d->dragging = 1;
        d->typing = 0;
        d->wantx = -1;
        return 1;
    }
    if (e->type == EV_MOVE && d->dragging) {
        if (e->y < y) scroll(d, -1);
        if (e->y > y + h) scroll(d, 1);
        spot(d, e->x, e->y, &d->cy, &d->cx);
        return 1;
    }
    if (e->type == EV_UP) { d->dragging = 0; return 0; }
    if (e->type != EV_KEY) return 0;
    char *s = d->ln[d->cy];
    KeySym k = e->key;
    int c = CTRL(e), sh = SHIFT(e), want = -1;
    if ((k == XK_Left || k == XK_Right) && line_dir(d, d->cy)) k = k == XK_Left ? XK_Right : XK_Left;      /* forward is on the left there */
    if (c && (k == XK_c || k == XK_x || k == XK_Insert)) {
        if (has_sel(d)) { char *t = doc_selection(d); clip_set(t); free(t); if (k == XK_x && !d->readonly) { remember(d, 0); cut_sel(d); d->dirty = 1; } }
    } else if (c && k == XK_a) { d->ax = d->ay = 0; d->cy = d->n - 1; d->cx = strlen(d->ln[d->cy]); return 1; }
    else if (k == XK_Left && !c) { if (has_sel(d) && !sh) { int a, b, p, q; order(d, &a, &b, &p, &q); d->cy = a; d->cx = b; } else if (d->cx) d->cx = back1(s, d->cx); else if (d->cy) { d->cy--; d->cx = strlen(d->ln[d->cy]); } keep = sh; }
    else if (k == XK_Right && !c) { if (has_sel(d) && !sh) { int a, b, p, q; order(d, &a, &b, &p, &q); d->cy = p; d->cx = q; } else if (s[d->cx]) d->cx = fwd1(s, d->cx); else if (d->cy < d->n - 1) { d->cy++; d->cx = 0; } keep = sh; }
    else if (k == XK_Left) { d->cx = word_left(s, d->cx); keep = sh; }
    else if (k == XK_Right) { d->cx = word_right(s, d->cx); keep = sh; }
    else if (k == XK_Up || k == XK_Down) { up_down(d, k == XK_Up ? -1 : 1); want = d->wantx; keep = sh; }
    else if (k == XK_Prior || k == XK_Next) { for (int i = 0; i < d->rows - 2; i++) up_down(d, k == XK_Prior ? -1 : 1); want = d->wantx; keep = sh; }
    else if (k == XK_Home) { if (c) d->cy = d->cx = 0; else { int a = 0; while (s[a] == ' ') a++; d->cx = d->cx == a ? 0 : a; } keep = sh; }
    else if (k == XK_End) { if (c) d->cy = d->n - 1; d->cx = strlen(d->ln[d->cy]); keep = sh; }
    else if (d->readonly) return 0;
    else if (c && k == XK_v) { char *t = clip_get(); if (*t) { remember(d, 0); put(d, t); } free(t); }
    else if (c && k == XK_z) step_undo(d, 1);
    else if (c && k == XK_y) step_undo(d, 0);
    else if (c && k == XK_d) { remember(d, 0); char *t = strdup(s); int cx = d->cx; d->cx = d->ax = strlen(s); d->ay = d->cy; put(d, "\n"); put(d, t); d->cx = d->ax = cx; free(t); }
    else if (k == XK_BackSpace) {
        if (has_sel(d)) { remember(d, 0); cut_sel(d); }
        else if (d->cx || d->cy) {
            remember(d, 2);
            if (c) d->ax = word_left(s, d->cx);
            else if (d->cx) {
                d->ax = back1(s, d->cx);
                int blank = 1;
                for (int i = 0; i < d->cx; i++) blank &= s[i] == ' ';
                if (blank && d->cx % 4 == 0) d->ax = d->cx - 4;
            }
            if (!d->cx) { d->ay = d->cy - 1; d->ax = strlen(d->ln[d->ay]); }
            cut_sel(d);
        }
        d->dirty = 1;
    } else if (k == XK_Delete) {
        if (has_sel(d)) { remember(d, 0); cut_sel(d); }
        else if (s[d->cx] || d->cy < d->n - 1) {
            remember(d, 3);
            if (s[d->cx]) d->ax = fwd1(s, d->cx); else { d->ay = d->cy + 1; d->ax = 0; }
            cut_sel(d);
        }
        d->dirty = 1;
    } else if (k == XK_Return && !c) {
        char in[200] = "\n";
        int i = 0;
        while (s[i] == ' ' && i < d->cx && i < 160) i++;
        memset(in + 1, ' ', i);
        in[i + 1] = 0;
        if (d->numbers && d->cx && s[d->cx - 1] == '{') strcat(in, "    ");
        remember(d, 0);
        put(d, in);
    } else if (k == XK_Tab || k == XK_ISO_Left_Tab) {
        int y0, x0, y1, x1;
        order(d, &y0, &x0, &y1, &x1);
        remember(d, 0);
        if (y0 != y1 || k == XK_ISO_Left_Tab) {         /* move whole lines in or out */
            for (int i = y0; i <= y1; i++) {
                char *l = d->ln[i];
                int n = strlen(l);
                if (k == XK_Tab) { l = d->ln[i] = realloc(l, n + 5); memmove(l + 4, l, n + 1); memset(l, ' ', 4); }
                else for (int q = 0; q < 4 && l[0] == ' '; q++) memmove(l, l + 1, strlen(l));
            }
            d->ay = y0; d->ax = 0; d->cy = y1; d->cx = strlen(d->ln[y1]);
            d->dirty = 1;
            show_cursor(d);
            return 1;
        }
        int n = 4 - columns(s, 0, d->cx) % 4;
        put(d, "    " + 4 - n);
    } else if (e->text[0] && !ALT(e)) {
        remember(d, e->text[0] == ' ' ? 0 : 1);
        if (d->numbers && e->text[0] == '}' && d->cx >= 4) {
            int blank = 1;
            for (int i = 0; i < d->cx; i++) blank &= s[i] == ' ';
            if (blank && !has_sel(d)) { d->ax = d->cx - 4; }
        }
        put(d, e->text);
    } else return 0;
    if (!keep && k != XK_c && k != XK_a) { d->ax = d->cx; d->ay = d->cy; }
    d->wantx = want;
    show_cursor(d);
    return 1;
}

void doc_draw(Doc *d, int x, int y, int w, int h, int focus) {
    int nw = 0;
    if (d->numbers) { nw = 2; for (int k = d->n; k >= 100; k /= 10) nw++; nw = nw * 8 + 8; }
    int cols = (w - nw - 14) / 8, rows = h / 10, state = 0;
    d->bx = x + nw + 3;
    d->by = y;
    if (cols < 4) cols = 4;
    int moved = d->cols != cols || d->rows != rows;
    d->cols = cols;
    d->rows = rows;
    if (moved) { d->tops = 0; show_cursor(d); }
    if (d->top >= d->n) { d->top = d->n - 1; d->tops = 0; }
    if (d->tops >= pieces(d, d->ln[d->top])) d->tops = 0;
    int off = side_scroll(d), y0, x0, y1, x1;
    order(d, &y0, &x0, &y1, &x1);
    rect(x, y, w, h, WHITE);
    static uint8_t col[8192];
    if (d->paint) for (int i = d->top > 400 ? d->top - 400 : 0; i < d->top; i++) d->paint(d->ln[i], strnlen(d->ln[i], 8191), col, &state);
    int row = 0;
    for (int i = d->top; i < d->n && row < rows; i++) {
        const char *s = d->ln[i];
        int len = strlen(s), a = 0, p = 0;
        memset(col, BLUE, len < 8191 ? len + 1 : 8192);
        if (d->paint) d->paint(s, len < 8191 ? len : 8191, col, &state);
        do {
            int e = piece(d, s, a);
            if (i == d->top && p < d->tops) { a = e; p++; continue; }
            int py = y + row * 10;
            if (i == d->mark) rect(x + nw, py, w - nw - 10, 10, LCYAN);
            if (d->numbers && !p) { char b[12]; snprintf(b, sizeof b, "%d", i + 1); text(x + nw - 8 - strlen(b) * 8, py + 1, b, i == d->cy ? RED : LGRAY, CLEAR); }
            lay_out(d, i, a, e);
            int n = lay.plain ? columns(s, a, e) : lay.n;
            for (int k = 0, j = a; k < n; k++, j = fwd1(s, j)) {
                int c = (lay.plain ? k : lay.at[k] + lay.shift) - off, px = d->bx + c * 8, in = (i > y0 || (i == y0 && j >= x0)) && (i < y1 || (i == y1 && j < x1));
                if (c < 0 || c > cols) continue;
                const char *q = s + j;
                unsigned u = utf8_next(&q);
                if (in) rect(px, py, 8, 10, HBG);
                letter(px, py + 1, !lay.plain && lay.lev[k] & 1 ? mirror(u) : u, in ? HFG : col[j < 8191 ? j : 8191]);
            }
            int tail = lay.dir ? lay.shift - 1 : n - off;           /* the end of a line is a part of the selection too */
            if (!s[e] && i < y1 && (i > y0 || (i == y0 && len >= x0)) && tail >= 0 && tail <= cols) rect(d->bx + tail * 8, py, 8, 10, HBG);
            if (focus && i == d->cy && d->cx >= a && (d->cx < e || (d->cx == e && !s[e]))) rect(d->bx + (caret(d, i, a, e, d->cx) - off) * 8 - 1, py, 2, 10, RED);
            a = e;
            p++;
            row++;
        } while (s[a] && row < rows);
    }
    int t = d->top;
    if (vscroll(x + w - 8, y, h, d->n + rows - 1, rows, &t)) { d->top = t < d->n ? t : d->n - 1; d->tops = 0; }
}
