/* Seer: looks at pictures, in full colour or painted with 16 colours. */
#include "z16.h"
#include <dirent.h>
#include <math.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static Pic pic;
static char path[1200], **list;
static int nlist, now, how = -1, turn_;
static double zoom;                             /* 0 = fit */

static int cmp(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }
static void find_others(void) {
    char d[1200];
    snprintf(d, sizeof d, "%s", path);
    char *s = strrchr(d, '/');
    if (!s) return;
    *s = 0;
    DIR *q = opendir(d[0] ? d : "/");
    struct dirent *e;
    while (nlist) free(list[--nlist]);
    while (q && (e = readdir(q))) if (e->d_name[0] != '.' && has_ext(e->d_name, PICTURES)) { list = realloc(list, sizeof *list * (nlist + 1)); char b[1500]; snprintf(b, sizeof b, "%s/%s", d, e->d_name); list[nlist++] = strdup(b); }
    if (q) closedir(q);
    qsort(list, nlist, sizeof *list, cmp);
    for (int i = 0; i < nlist; i++) if (!strcmp(list[i], path)) now = i;
}
static int load(const char *p) {
    Pic q;
    snprintf(path, sizeof path, "%s", p);
    free(pic.px);
    pic.px = NULL;
    zoom = turn_ = 0;
    if (!pic_load(p, &q)) return 0;
    pic = q;
    return 1;
}
static void rotate(void) {
    if (!pic.px) return;
    Pic q = { pic.h, pic.w, malloc((size_t)pic.w * pic.h * 4) };
    for (int y = 0; y < pic.h; y++) for (int x = 0; x < pic.w; x++) q.px[(size_t)x * q.w + (pic.h - 1 - y)] = pic.px[(size_t)y * pic.w + x];
    free(pic.px);
    pic = q;
    turn_ = (turn_ + 1) & 3;
}
/* Averages when shrinking, repeats when growing. */
static uint32_t *scale(int w, int h) {
    uint32_t *o = malloc((size_t)w * h * 4);
    for (int y = 0; y < h; y++) {
        int y0 = (long)y * pic.h / h, y1 = (long)(y + 1) * pic.h / h;
        if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < w; x++) {
            int x0 = (long)x * pic.w / w, x1 = (long)(x + 1) * pic.w / w, sy = (y1 - y0 + 3) / 4, sx;
            if (x1 <= x0) x1 = x0 + 1;
            sx = (x1 - x0 + 3) / 4;
            unsigned r = 0, g = 0, b = 0, n = 0;
            for (int v = y0; v < y1; v += sy) for (int u = x0; u < x1; u += sx) { uint32_t c = pic.px[(size_t)v * pic.w + u]; r += c >> 16 & 255; g += c >> 8 & 255; b += c & 255; n++; }
            o[(size_t)y * w + x] = (r / n) << 16 | (g / n) << 8 | (b / n);
        }
    }
    return o;
}

int seer_main(int argc, char **argv) {
    z_init();
    if (argc > 1) { char p[1200]; if (full_path(argv[1], p, sizeof p)) { load(p); find_others(); } }
    else {                                      /* newest picture first */
        char o[1300];
        sh_out(o, sizeof o, "cd \"$HOME/Pictures\" 2>/dev/null && ls -t | grep -iE '\\.(png|jpe?g|gif|bmp|webp)$' | head -1");
        o[strcspn(o, "\n")] = 0;
        if (o[0]) { char p[1400]; snprintf(p, sizeof p, "%s/Pictures/%s", home_dir(), o); load(p); find_others(); }
    }
    Win *v = z_app("seer", "Seer", "seer", 460, 320, 0);
    int stale = 1, full = 0, ox = 0, oy = 0, lx = 0, ly = 0, pan = 0, show = 0;
    long next = 0;
    static uint8_t *small;
    int sw = 0, sh = 0;
    char title[300] = "", t[300], note[200] = "";
    Ev e = { .type = EV_TICK };
    for (;;) {
        int W = v->w, H = v->h, act = 0, top = full ? 0 : 18, bot = full ? 0 : 13, aw = W, ah = H - top - bot;
        zg = v;
        ui = &e;
        if (e.type == EV_KEY) {
            KeySym k = e.key;
            act = k == XK_Right || k == XK_space || k == XK_Next ? 1 : k == XK_Left || k == XK_BackSpace || k == XK_Prior ? 2 : k == XK_plus || k == XK_equal ? 3 : k == XK_minus ? 4 : k == XK_0 ? 5 : k == XK_r ? 6 : k == XK_c ? 7 : k == XK_f || k == XK_F11 ? 8
                : k == XK_Delete ? 11 : k == XK_Escape ? full ? 8 : 12 : CTRL(&e) && k == XK_o ? 9 : 0;
        }
        if (e.type == EV_WHEEL && over(0, top, aw, ah)) act = e.button > 0 ? 3 : 4;
        if (e.type == EV_RESIZE || e.type == EV_THEME) stale = 1;
        if (e.type == EV_DOWN && over(0, top, aw, ah)) { if (dblclick()) act = 8; pan = 1; lx = e.x; ly = e.y; }
        if (e.type == EV_UP) pan = 0;
        if (e.type == EV_MOVE && pan && zoom) { ox += (lx - e.x) * zscale; oy += (ly - e.y) * zscale; lx = e.x; ly = e.y; stale = 1; }
        if (show && z_ms() > next) { act = 1; next = z_ms() + 5000; }
        double fit = pic.px ? fmin((double)aw * zscale / pic.w, (double)ah * zscale / pic.h) : 1, k = zoom ? zoom : fit > 1 && pic.w > 64 ? 1 : fit;
        if (!zoom && fit > 1) k = pic.w <= 64 ? floor(fit) : fit >= 2 && pic.w * 2 < aw * zscale ? floor(fit > 4 ? 4 : fit) : 1;
        rect(0, 0, W, H, full ? PIC(BLACK) : WHITE);
        if (!pic.px) text(12, top + 12, path[0] ? "This picture can't be opened." : "Open a picture, or put some in the Pictures folder.", DGRAY, CLEAR);
        else if (how >= 0) {                    /* 16 colours, in our big pixels */
            int w = pic.w * k / zscale + .5, h = pic.h * k / zscale + .5;
            w = w < 1 ? 1 : w > 4000 ? 4000 : w; h = h < 1 ? 1 : h > 4000 ? 4000 : h;
            if (stale || w != sw || h != sh) { free(small); small = malloc((size_t)w * h); pic_dither(&pic, w, h, small, how); sw = w; sh = h; z_rgb(v, 0, 0, 0, 0, NULL); stale = 0; }
            int mx = w - aw, my = h - ah, cx = ox / zscale, cy = oy / zscale;
            cx = mx <= 0 ? mx / 2 : cx < 0 ? 0 : cx > mx ? mx : cx; cy = my <= 0 ? my / 2 : cy < 0 ? 0 : cy > my ? my : cy;
            for (int y = 0; y < ah; y++) for (int x = 0; x < aw; x++) { int u = x + cx, q = y + cy; if (u >= 0 && q >= 0 && u < w && q < h) pset(x, y + top, VGAC(small[(size_t)q * w + u])); }
        } else if (stale) {
            int w = pic.w * k + .5, h = pic.h * k + .5, vw = aw * zscale, vh = ah * zscale;
            w = w < 1 ? 1 : w; h = h < 1 ? 1 : h;
            if ((long)w * h > 60000000L) { zoom = k = sqrt(60000000.0 / pic.w / pic.h); w = pic.w * k; h = pic.h * k; }
            uint32_t *s = scale(w, h);
            int cw = w < vw ? w : vw, ch = h < vh ? h : vh, mx = w - vw, my = h - vh;
            ox = mx <= 0 ? 0 : ox < 0 ? 0 : ox > mx ? mx : ox; oy = my <= 0 ? 0 : oy < 0 ? 0 : oy > my ? my : oy;
            uint32_t *c = malloc((size_t)cw * ch * 4);
            for (int y = 0; y < ch; y++) memcpy(c + (size_t)y * cw, s + (size_t)(y + oy) * w + ox, cw * 4);
            z_rgb(v, (vw - cw) / 2 / zscale, top + (vh - ch) / 2 / zscale, cw, ch, c);
            free(c);
            free(s);
            stale = 0;
        }
        if (!full) {
            int x = 4;
            rect(0, 0, W, 18, WHITE);
            if (tool(&x, 2, "Open", BLUE)) act = 9;
            if (tool(&x, 2, "◄", BLUE)) act = 2;
            if (tool(&x, 2, "►", BLUE)) act = 1;
            if (tool(&x, 2, "-", DGRAY)) act = 4;
            if (tool(&x, 2, "+", DGRAY)) act = 3;
            if (tool(&x, 2, "Fit", DGRAY)) act = 5;
            if (tool(&x, 2, "Turn", CYAN)) act = 6;
            if (tool(&x, 2, how < 0 ? "16 colours" : how == 0 ? "Flat" : how == 1 ? "Pattern" : "Spread", PURPLE)) act = 7;
            if (tool(&x, 2, "More ▼", DGRAY)) act = 10;
            rect(0, H - 13, W, 13, BLUE);
            if (note[0]) text(6, H - 10, note, WHITE, CLEAR);
            else if (pic.px) textf(6, H - 10, WHITE, "%d x %d   %d%%   picture %d of %d%s", pic.w, pic.h, (int)(k * 100 + .5), now + 1, nlist, show ? "   slide show" : "");
        }
        z_present(v);
        const char *b = strrchr(path, '/');
        snprintf(t, sizeof t, "Seer  %.200s", b ? b + 1 : "");
        if (strcmp(t, title)) { z_title(v, t); strcpy(title, t); }
        if (e.type == EV_CLOSE) return 0;
        if (act && act != 10) note[0] = 0;
        if ((act == 1 || act == 2) && nlist) { now = (now + (act == 1 ? 1 : nlist - 1)) % nlist; char q[1200]; strcpy(q, list[now]); load(q); stale = 1; ox = oy = 0; }
        if (act == 3 || act == 4) {
            double was = k;
            zoom = act == 3 ? k * 1.25 : k / 1.25;
            if (fabs(zoom - 1) < .1) zoom = 1;
            zoom = zoom < .02 ? .02 : zoom > 16 ? 16 : zoom;
            ox = (ox + aw * zscale / 2) * zoom / was - aw * zscale / 2;
            oy = (oy + ah * zscale / 2) * zoom / was - ah * zscale / 2;
            stale = 1;
        }
        if (act == 5) { zoom = 0; stale = 1; }
        if (act == 6) { rotate(); stale = 1; }
        if (act == 7) { how = how == -1 ? 2 : how - 1; stale = 1; z_rgb(v, 0, 0, 0, 0, NULL); }
        if (act == 8) { full = !full; wm_tell(v->id, "_NET_WM_STATE", full, A("_NET_WM_STATE_FULLSCREEN"), 0, 2, 0); stale = 1; }
        if (act == 9) { char p[1200]; snprintf(p, sizeof p, "%s", path[0] ? path : home_dir()); if (path[0]) *strrchr(p, '/') = 0; else strcat(p, "/Pictures"); if (ask_file("Open picture", p, sizeof p, 0, PICTURES)) { load(p); find_others(); stale = 1; } }
        if (act == 10) {
            static const Item m[] = { { .label = "Full screen", .key = "F" }, { .label = "Slide show" }, { .label = "-" }, { .label = "Paint on it in Pigment" }, { .label = "Use as wallpaper" }, { .label = "Save in 16 colours" }, { .label = "-" }, { .label = "To the trash", .key = "Del" }, { NULL } };
            int c = popup_here(m);
            if (c == 0) act = 8;
            if (c == 1) { show = !show; next = z_ms() + 5000; }
            if (c == 3 && pic.px) { char *q = quote(path), d[1300]; snprintf(d, sizeof d, "zigui pigment %s", q); launch(d); free(q); }
            if (c == 4 && pic.px) { conf_set("wallpaper", path); settings_changed(); }
            if (c == 5 && pic.px) {
                double s = fmin(1, 960.0 / pic.w);
                int w = pic.w * s, h = pic.h * s;
                uint8_t *q = malloc((size_t)w * h);
                Pic o = { w, h, malloc((size_t)w * h * 4) };
                char p[1300];
                pic_dither(&pic, w, h, q, how < 0 ? 2 : how);
                for (int i = 0; i < w * h; i++) o.px[i] = colour_rgb(VGAC(q[i]));
                snprintf(p, sizeof p, "%.*s (16 colours).png", (int)(strrchr(path, '.') - path), path);
                snprintf(note, sizeof note, pic_save(p, &o) ? "Saved as %.150s" : "Could not save it here.", strrchr(p, '/') + 1);
                free(q); free(o.px);
                find_others();
            }
            if (c == 7) act = 11;
            if (act == 8) { full = !full; wm_tell(v->id, "_NET_WM_STATE", full, A("_NET_WM_STATE_FULLSCREEN"), 0, 2, 0); stale = 1; }
        }
        if (act == 11 && pic.px && ask("Trash", "trash", "Move this picture to the trash?", "Yes", "No", NULL) == 0) { file_trash(path); int i = now; find_others(); if (nlist) { now = i < nlist ? i : 0; char q[1200]; strcpy(q, list[now]); load(q); } else { free(pic.px); pic.px = NULL; path[0] = 0; z_rgb(v, 0, 0, 0, 0, NULL); } stale = 1; }
        if (act == 12) return 0;
        if (act || stale) { e.type = EV_TICK; continue; }
        ui = NULL;
        z_next(show ? 300 : 1000, &e);
    }
}
