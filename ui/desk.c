/* The desktop itself: background, icons that can be dragged, a selection frame and the right-click menus. */
#include "z16.h"
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <X11/Xatom.h>
#include <X11/extensions/Xrandr.h>

enum { APP, FIL, USB, TRASH };
typedef struct { int kind, x, y, sel, dir, ax, ay; char id[300], label[300], path[700], cmd[80]; const char *icon; } Ico;
enum { MAXI = 300, CW = 84, CH = 55, TOP = 13, BOT = 15 };
static Ico ic[MAXI], old[MAXI];
static int n, W, H, trash_full;
static uint8_t *back;
static char wall[700];

/* ------------------------------------------------------------- background */
/* Also put behind everything, so other monitors and see-through menus have it too. */
static void set_root(void) {
    int scr = DefaultScreen(zd), dw = DisplayWidth(zd, scr), dh = DisplayHeight(zd, scr), nm = 0;
    static Pixmap last;
    Pixmap p = XCreatePixmap(zd, zroot, dw, dh, DefaultDepth(zd, scr));
    GC g = XCreateGC(zd, p, 0, NULL);
    XSetForeground(zd, g, 0);
    XFillRectangle(zd, p, g, 0, 0, dw, dh);
    XRRMonitorInfo *m = XRRGetMonitors(zd, zroot, True, &nm);
    for (int i = 0; i < nm; i++) {
        int w = (m[i].width + zscale - 1) / zscale, h = (m[i].height + zscale - 1) / zscale, main = m[i].x == zmx && m[i].y == zmy;
        uint8_t *px = main && w <= W && h <= H ? back : malloc((size_t)w * h);
        if (px != back) wall_paint(px, w, h, wall);
        int pw = px == back ? W : w;
        XImage *im = XCreateImage(zd, DefaultVisual(zd, scr), DefaultDepth(zd, scr), ZPixmap, 0, malloc((size_t)w * zscale * h * zscale * 4), w * zscale, h * zscale, 32, 0);
        for (int y = 0; y < h * zscale; y++) {
            uint32_t *o = (uint32_t *)(im->data + (size_t)y * im->bytes_per_line);
            const uint8_t *s = px + (size_t)(y / zscale) * pw;
            for (int x = 0; x < w * zscale; x++) o[x] = colour_rgb(s[x / zscale]);
        }
        XPutImage(zd, p, g, im, 0, 0, m[i].x, m[i].y, w * zscale, h * zscale);
        XDestroyImage(im);
        if (px != back) free(px);
    }
    if (m) XRRFreeMonitors(m);
    XChangeProperty(zd, zroot, A("_XROOTPMAP_ID"), XA_PIXMAP, 32, PropModeReplace, (unsigned char *)&p, 1);
    XSetWindowBackgroundPixmap(zd, zroot, p);
    XClearWindow(zd, zroot);
    XFreeGC(zd, g);
    if (last) XFreePixmap(zd, last);
    last = p;
    XFlush(zd);
}

static void paint_back(void) {
    char *w = conf_get("wallpaper", "temple");
    snprintf(wall, sizeof wall, "%s", w);
    free(w);
    wall_paint(back, W, H, wall);
}

/* ------------------------------------------------------------- icons */
static void places(int save) {
    char p[600], l[900];
    FILE *f = fopen(conf_path("desktop-places", p, sizeof p), save ? "w" : "r");
    if (!f) return;
    if (save) for (int i = 0; i < n; i++) fprintf(f, "%d %d %s\n", ic[i].x, ic[i].y, ic[i].id);
    else while (fgets(l, sizeof l, f)) {
        int x, y, at;
        l[strcspn(l, "\n")] = 0;
        if (sscanf(l, "%d %d %n", &x, &y, &at) != 2) continue;
        for (int i = 0; i < n; i++) if (ic[i].x < 0 && !strcmp(ic[i].id, l + at) && x < zlw - 40 && y < zlh - 60) { ic[i].x = x; ic[i].y = y; }
    }
    fclose(f);
}

static int taken(int x, int y, int me) {
    for (int i = 0; i < n; i++) if (i != me && ic[i].x >= 0 && abs(ic[i].x - x) < CW / 2 + 8 && abs(ic[i].y - y) < CH / 2 + 8) return 1;
    return 0;
}

static void find_room(int i) {
    for (int x = 6; x + CW < zlw; x += CW)
        for (int y = TOP + 6; y + CH < zlh - BOT + 4; y += CH) if (!taken(x, y, i)) { ic[i].x = x; ic[i].y = y; return; }
    ic[i].x = 6 + (i * 13) % (zlw - CW);
    ic[i].y = TOP + 6;
}

static Ico *add(int kind, const char *id, const char *label, const char *icon) {
    if (n >= MAXI) return NULL;
    Ico *t = &ic[n++];
    memset(t, 0, sizeof *t);
    t->kind = kind;
    t->x = -1;
    t->icon = icon;
    snprintf(t->id, sizeof t->id, "%s", id);
    snprintf(t->label, sizeof t->label, "%s", label);
    return t;
}

static int by_label(const void *a, const void *b) { return strcasecmp(((Ico *)a)->label, ((Ico *)b)->label); }

static void add_folder(const char *dir, int kind) {
    DIR *d = opendir(dir);
    struct dirent *e;
    struct stat s;
    int from = n;
    char p[900], id[300];
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (stat(p, &s)) continue;
        snprintf(id, sizeof id, "%s:%s", kind == USB ? "usb" : "file", e->d_name);
        Ico *t = add(kind, id, e->d_name, kind == USB ? "usb" : file_icon(p, S_ISDIR(s.st_mode)));
        if (!t) break;
        t->dir = S_ISDIR(s.st_mode);
        snprintf(t->path, sizeof t->path, "%s", p);
    }
    if (d) closedir(d);
    qsort(ic + from, n - from, sizeof *ic, by_label);
}

static void load_icons(void) {
    int was = n;
    memcpy(old, ic, sizeof(Ico) * n);
    n = 0;
    Ico *h = add(APP, "app:home", "Home", "home");
    snprintf(h->cmd, sizeof h->cmd, "zigui scribe");
    char *list = conf_get("desktop-apps", "scribe,shell,pigment,studio,market,ur,watch,control"), *ctx, p[700];
    for (char *t = strtok_r(list, ",", &ctx); t; t = strtok_r(NULL, ",", &ctx))
        for (int i = 0; i < nzapps; i++)
            if (!strcmp(zapps[i].id, t)) {
                char id[80];
                snprintf(id, sizeof id, "app:%s", t);
                const char *s = !strcmp(t, "shell") ? "Shell" : !strcmp(t, "studio") ? "Studio" : !strcmp(t, "market") ? "Market" : !strcmp(t, "control") ? "Control" : zapps[i].name;
                Ico *k = add(APP, id, s, zapps[i].icon);
                if (k) snprintf(k->cmd, sizeof k->cmd, "%s", zapps[i].cmd);
            }
    free(list);
    add(TRASH, "trash", "Trash", "trash");
    trash_full = trash_count() > 0;
    snprintf(p, sizeof p, "%s/USB", home_dir());
    add_folder(p, USB);
    snprintf(p, sizeof p, "%s/Desktop", home_dir());
    mkdir(p, 0755);
    add_folder(p, FIL);
    for (int i = 0; i < n; i++) for (int k = 0; k < was; k++) if (!strcmp(ic[i].id, old[k].id)) { ic[i].x = old[k].x; ic[i].y = old[k].y; ic[i].sel = old[k].sel; }
    places(0);
    for (int i = 0; i < n; i++) if (ic[i].x < 0) find_room(i);
}

static long stamp(void) {               /* changes when something on the desktop changed */
    char p[600];
    struct stat s;
    long t = 0;
    static const char *const d[] = { "Desktop", "USB", ".local/share/Trash/files" };
    for (int i = 0; i < 3; i++) { snprintf(p, sizeof p, "%s/%s", home_dir(), d[i]); if (!stat(p, &s)) t = t * 31 + s.st_mtim.tv_sec * 1000 + s.st_mtim.tv_nsec / 1000000; }
    return t;
}

static void outlined(int x, int y, const char *s, int max) {
    static const int d[][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 } };
    for (int i = 0; i < 5; i++) textn(x + d[i][0], y + d[i][1], s, max, PIC(BLACK), CLEAR);
    textn(x, y, s, max, PIC(WHITE), CLEAR);
}

static void draw_icon(const Ico *t, int x, int y) {
    if (t->sel) shade(x + 4, y, CW - 8, CH - 6, HBG);
    icon_big(x + CW / 2 - 16, y + 2, t->icon, 2);
    if (t->kind == TRASH && trash_full) { rect(x + CW / 2 - 7, y + 3, 6, 5, PIC(WHITE)); rect(x + CW / 2 + 1, y + 1, 6, 7, PIC(LGRAY)); }
    int l = ulen(t->label), k = l > 10 ? 10 : l;
    if (t->sel) { rect(x + CW / 2 - k * 4 - 2, y + 37, k * 8 + 4, 10, HBG); textn(x + CW / 2 - k * 4, y + 38, t->label, 10, HFG, CLEAR); }
    else outlined(x + CW / 2 - k * 4, y + 38, t->label, 10);
}

static int icon_at(int x, int y) {
    for (int i = n - 1; i >= 0; i--) if (x >= ic[i].x + 14 && x < ic[i].x + CW - 14 && y >= ic[i].y && y < ic[i].y + 36) return i;
    for (int i = n - 1; i >= 0; i--) { int k = ulen(ic[i].label); if (k > 10) k = 10; if (abs(x - ic[i].x - CW / 2) <= k * 4 + 2 && y >= ic[i].y + 36 && y < ic[i].y + 48) return i; }
    return -1;
}

static void open_icon(const Ico *t) {
    if (t->kind == APP) launch(t->cmd);
    else if (t->kind == TRASH) launch("zigui scribe trash:");
    else open_path(t->path);
}

static void select_none(void) { for (int i = 0; i < n; i++) ic[i].sel = 0; }

static void set_list(const char *id, int on) {      /* app icons on or off the desktop */
    char *l = conf_get("desktop-apps", "scribe,shell,pigment,studio,market,ur,watch,control"), o[600] = "", *ctx;
    for (char *t = strtok_r(l, ",", &ctx); t; t = strtok_r(NULL, ",", &ctx)) if (strcmp(t, id)) { if (o[0]) strcat(o, ","); strcat(o, t); }
    if (on) { if (o[0]) strcat(o, ","); strcat(o, id); }
    conf_set("desktop-apps", o);
    free(l);
}

static void to_trash(void) {
    for (int i = 0; i < n; i++) if (ic[i].sel && ic[i].kind == FIL) file_trash(ic[i].path);
    play_sound("trash");
}

static void clip_selected(const char *how) {
    char *p[MAXI];
    int k = 0;
    for (int i = 0; i < n; i++) if (ic[i].sel && ic[i].kind == FIL) p[k++] = ic[i].path;
    if (k) file_clip(how, p, k);
}

static void paste(void) {
    char p[600], err[300];
    snprintf(p, sizeof p, "%s/Desktop", home_dir());
    if (file_paste(p, err, sizeof err) < 0) ask("Paste", "scribe", err, "OK", NULL, NULL);
}

static void tidy(void) { for (int i = 0; i < n; i++) ic[i].x = -1; for (int i = 0; i < n; i++) find_room(i); places(1); }

static void icon_menu(int i) {
    Ico *t = &ic[i];
    if (t->kind == APP) {
        static const Item m[] = { { .label = "Open" }, { .label = "-" }, { .label = "Take off the desktop" }, { NULL } };
        int k = popup_here(m);
        if (k == 0) open_icon(t);
        if (k == 2) { if (!strcmp(t->id, "app:home")) ask("Desktop", "home", "Home always stays on the desktop.", "OK", NULL, NULL); else set_list(t->id + 4, 0); }
    } else if (t->kind == TRASH) {
        Item m[] = { { .label = "Open" }, { .label = "Empty the trash", .off = !trash_full }, { NULL } };
        int k = popup_here(m);
        if (k == 0) open_icon(t);
        if (k == 1 && ask("Trash", "trash", "Delete everything in the trash for good?", "Delete", "Keep", NULL) == 0) { trash_empty(); play_sound("trash"); }
    } else if (t->kind == USB) {
        static const Item m[] = { { .label = "Open" }, { .label = "Eject" }, { NULL } };
        int k = popup_here(m);
        if (k == 0) open_icon(t);
        if (k == 1) { char *q = quote(t->path), c[900]; snprintf(c, sizeof c, "ziggurat-eject %s", q); launch(c); free(q); }
    } else {
        static const Item m[] = { { .label = "Open" }, { .label = "Edit as text" }, { .label = "-" }, { .label = "Copy", .key = "Ctrl+C" }, { .label = "Cut", .key = "Ctrl+X" },
            { .label = "Rename", .key = "F2" }, { .label = "To the trash", .key = "Del" }, { .label = "-" }, { .label = "Use as wallpaper" }, { .label = "About this file" }, { NULL } };
        int k = popup_here(m);
        if (k == 0) open_icon(t);
        if (k == 1) { char *q = quote(t->path), c[900]; snprintf(c, sizeof c, "zigui nisaba %s", q); launch(c); free(q); }
        if (k == 3 || k == 4) clip_selected(k == 3 ? "copy" : "move");
        if (k == 5) file_rename(t->path);
        if (k == 6) to_trash();
        if (k == 8) { if (has_ext(t->path, PICTURES)) { conf_set("wallpaper", t->path); settings_changed(); } else ask("Wallpaper", "picture", "That is not a picture.", "OK", NULL, NULL); }
        if (k == 9) file_info(t->path);
    }
}

static int in_list(const char *l, const char *id) {            /* a whole word: "ark" is not in "market" */
    size_t k = strlen(id);
    for (const char *p = l; (p = strstr(p, id)); p++) if ((p == l || p[-1] == ',') && (!p[k] || p[k] == ',')) return 1;
    return 0;
}

static void desk_menu(void) {
    Item walls[16] = { 0 }, cols[12] = { 0 }, sizes[20] = { 0 }, puts[30] = { 0 };
    static char modes[16][24], mark[60][60];
    int k = 0, q = 0, now, nm = 0;
    char *w = conf_get("wallpaper", "temple");
    for (; wall_names[k][0]; k++) { snprintf(mark[q], 60, "%s %s", strcmp(w, wall_names[k][0]) ? " " : "•", wall_names[k][1]); walls[k].label = mark[q++]; }
    walls[k].label = "-";
    walls[k + 1].label = "  A picture ...";
    walls[k + 2].label = "  Tiles from a picture ...";
    int nw = k;
    free(w);
    for (k = 0; k < theme_count(); k++) { snprintf(mark[q], 60, "%s %s", k == theme_now() ? "•" : " ", theme_title(k)); cols[k].label = mark[q++]; }
    nm = screen_modes(modes, 14, &now);
    for (k = 0; k < nm; k++) { snprintf(mark[q], 60, "%s %s", k == now ? "•" : " ", modes[k]); sizes[k].label = mark[q++]; }
    if (!nm) { sizes[0].label = "Can't be changed here"; sizes[0].off = 1; }
    char *list = conf_get("desktop-apps", "scribe,shell,pigment,studio,market,ur,watch,control");
    const char *ids[30];
    for (k = 0, now = 0; k < nzapps && now < 28; k++) if (!in_list(list, zapps[k].id)) { puts[now].label = zapps[k].name; ids[now++] = zapps[k].id; }
    if (!now) { puts[0].label = "They are all here"; puts[0].off = 1; }
    free(list);
    const Item m[] = { { .label = "New folder" }, { .label = "New text" }, { .label = "Paste", .off = !file_clip_full(), .key = "Ctrl+V" }, { .label = "-" }, { .label = "Open Shell" }, { .label = "Open Scribe" },
        { .label = "-" }, { .label = "Change wallpaper", .sub = walls }, { .label = "Colours", .sub = cols }, { .label = "Screen size", .sub = sizes }, { .label = "Put on the desktop", .sub = puts },
        { .label = "-" }, { .label = "All settings" }, { .label = "About this PC" }, { .label = "Line up icons" }, { .label = "Refresh" }, { .label = "-" }, { .label = "Restart" }, { .label = "Turn off" }, { NULL } };
    k = popup_here(m);
    char p[1200] = "", c[200];
    snprintf(p, sizeof p, "%s/Desktop", home_dir());
    if (k == 0 || k == 1) { char o[1200]; file_new(p, k == 0, o, sizeof o); }
    if (k == 2) paste();
    if (k == 4) launch("terminal");
    if (k == 5) launch("zigui scribe");
    if (k >= 800 && k < 900) {
        k -= 800;
        if (k < nw) conf_set("wallpaper", wall_names[k][0]);
        else {
            snprintf(p, sizeof p, "%s/Pictures", home_dir());
            if (!ask_file("Choose a picture", p, sizeof p - 8, 0, PICTURES)) return;
            if (k == nw + 2) { memmove(p + 5, p, strlen(p) + 1); memcpy(p, "tile:", 5); }
            conf_set("wallpaper", p);
        }
        settings_changed();
    }
    if (k >= 900 && k < 1000) theme_set(theme_name(k - 900));
    if (k >= 1000 && k < 1100) { snprintf(c, sizeof c, "ziggurat-screen %s", modes[k - 1000]); launch(c); }
    if (k >= 1100 && k < 1200) set_list(ids[k - 1100], 1);
    if (k == 12) launch("zigui control");
    if (k == 13) launch("zigui enki");
    if (k == 14) tidy();
    if (k == 15) paint_back();
    if (k == 17) launch("zigui bye restart");
    if (k == 18) launch("zigui power");
}

int desk_main(int argc, char **argv) {
    (void)argc; (void)argv;
    z_init();
    W = zlw + (zmw % zscale != 0);
    H = zlh + (zmh % zscale != 0);
    back = malloc((size_t)W * H);
    paint_back();
    set_root();
    Win *v = z_open("desk", "Desktop", 0, 0, W, H, Z_DESKTOP | Z_FIXED);
    XMoveWindow(zd, v->id, zmx, zmy);
    XMapWindow(zd, v->id);
    XLowerWindow(zd, v->id);
    XSelectInput(zd, zroot, PropertyChangeMask | StructureNotifyMask);
    int rw = DisplayWidth(zd, DefaultScreen(zd)), rh = DisplayHeight(zd, DefaultScreen(zd));
    load_icons();
    long st = stamp();
    enum { NONE, BAND, MAYBE, DRAG } mode = NONE;
    int bx = 0, by = 0, on = -1, cur = -1;
    Ev e = { .type = EV_TICK };
    for (;;) {
        int again = 0;
        zg = v;
        ui = &e;
        if (e.type == EV_THEME) { char o[700]; strcpy(o, wall); char *w = conf_get("wallpaper", "temple"); if (strcmp(o, w)) paint_back(); free(w); set_root(); load_icons(); }
        if (e.type == EV_DOWN && e.win == v) {
            int i = icon_at(e.x, e.y);
            if (e.button == 1) {
                bx = e.x; by = e.y;
                if (i < 0) { if (!CTRL(&e)) select_none(); mode = BAND; cur = -1; }
                else if (dblclick()) { open_icon(&ic[i]); mode = NONE; }
                else {
                    if (CTRL(&e)) ic[i].sel = !ic[i].sel;
                    else if (!ic[i].sel) { select_none(); ic[i].sel = 1; }
                    on = cur = i;
                    mode = MAYBE;
                    for (int k = 0; k < n; k++) { ic[k].ax = ic[k].x; ic[k].ay = ic[k].y; }
                }
            } else if (e.button == 3) {
                mode = NONE;
                if (i >= 0) { if (!ic[i].sel) { select_none(); ic[i].sel = 1; } } else select_none();
                memcpy(v->px, back, (size_t)W * H);
                for (int k = 0; k < n; k++) draw_icon(&ic[k], ic[k].x, ic[k].y);
                z_present(v);
                XSync(zd, False);
                if (i >= 0) { char id[300]; strcpy(id, ic[i].id); icon_menu(i); } else desk_menu();
                load_icons();
                st = stamp();
                again = 1;
            }
        } else if (e.type == EV_MOVE && mode == BAND) {
            int x0 = bx < e.x ? bx : e.x, x1 = bx < e.x ? e.x : bx, y0 = by < e.y ? by : e.y, y1 = by < e.y ? e.y : by;
            for (int k = 0; k < n; k++) ic[k].sel = ic[k].x + 18 < x1 && ic[k].x + CW - 18 > x0 && ic[k].y < y1 && ic[k].y + 46 > y0;
        } else if (e.type == EV_MOVE && (mode == MAYBE || mode == DRAG)) {
            if (abs(e.x - bx) + abs(e.y - by) > 4) mode = DRAG;
        } else if (e.type == EV_UP && e.button == 1) {
            if (mode == DRAG) {
                int over_i = -1, dx = e.x - bx, dy = e.y - by;
                for (int k = 0; k < n; k++) if (!ic[k].sel && e.x >= ic[k].x + 14 && e.x < ic[k].x + CW - 14 && e.y >= ic[k].y && e.y < ic[k].y + 40) over_i = k;
                int target = over_i >= 0 && (ic[over_i].kind == TRASH || ic[over_i].dir || !strcmp(ic[over_i].id, "app:home"));
                if (target && ic[over_i].kind == TRASH) {
                    for (int k = 0; k < n; k++) if (ic[k].sel && ic[k].kind == APP && strcmp(ic[k].id, "app:home")) set_list(ic[k].id + 4, 0);
                    to_trash();
                } else if (target) {
                    char err[300], where[700];
                    snprintf(where, sizeof where, "%s", ic[over_i].kind == APP ? home_dir() : ic[over_i].path);
                    clip_selected(ic[over_i].kind == USB ? "copy" : "move");
                    if (file_clip_full() && file_paste(where, err, sizeof err) < 0) ask("Move", "scribe", err, "OK", NULL, NULL);
                } else {
                    for (int k = 0; k < n; k++) if (ic[k].sel) {
                        int x = ic[k].ax + dx, y = ic[k].ay + dy;
                        x = x < 0 ? 0 : x > zlw - CW ? zlw - CW : x;
                        y = y < TOP + 2 ? TOP + 2 : y > zlh - BOT - CH + 6 ? zlh - BOT - CH + 6 : y;
                        ic[k].x = (x - 6 + CW / 4) / (CW / 2) * (CW / 2) + 6;
                        ic[k].y = y;
                    }
                    places(1);
                }
                load_icons();
                st = stamp();
            } else if (mode == MAYBE && on >= 0 && !CTRL(&e)) { select_none(); if (on < n) ic[on].sel = 1; }
            mode = NONE;
        } else if (e.type == EV_KEY) {
            int k = cur < 0 ? 0 : cur, best = -1, bd = 1 << 30, dx = (e.key == XK_Right) - (e.key == XK_Left), dy = (e.key == XK_Down) - (e.key == XK_Up);
            if (dx || dy) {
                for (int i = 0; cur >= 0 && i < n; i++) {
                    int ax = (ic[i].x - ic[k].x) * (dx ? dx : 1), ay = (ic[i].y - ic[k].y) * (dy ? dy : 1);
                    int along = dx ? ax : ay, side = abs(dx ? ay : ax);
                    if (i != k && along > 10 && along + side * 3 < bd) { bd = along + side * 3; best = i; }
                }
                if (cur < 0) best = 0;
                if (best >= 0) { select_none(); ic[cur = best].sel = 1; }
            } else if (e.key == XK_Return) { for (int i = 0; i < n; i++) if (ic[i].sel) open_icon(&ic[i]); }
            else if (e.key == XK_Delete) to_trash();
            else if (e.key == XK_F2) { for (int i = 0; i < n; i++) if (ic[i].sel && ic[i].kind == FIL) { file_rename(ic[i].path); break; } }
            else if (e.key == XK_Escape) select_none();
            else if (CTRL(&e) && e.key == XK_a) { for (int i = 0; i < n; i++) ic[i].sel = 1; }
            else if (CTRL(&e) && (e.key == XK_c || e.key == XK_x)) clip_selected(e.key == XK_c ? "copy" : "move");
            else if (CTRL(&e) && e.key == XK_v) paste();
            if (stamp() != st) { load_icons(); st = stamp(); }
        } else if (e.type == EV_OTHER && e.xe.type == ConfigureNotify && e.xe.xconfigure.window == zroot
                   && (e.xe.xconfigure.width != rw || e.xe.xconfigure.height != rh)) return 3;      /* new screen size: start again */
        else if (e.type == EV_OTHER) { z_next(1500, &e); continue; }
        if (e.type == EV_TICK && stamp() != st) { load_icons(); st = stamp(); }

        zg = v;
        memcpy(v->px, back, (size_t)W * H);
        for (int k = 0; k < n; k++) if (mode != DRAG || !ic[k].sel) draw_icon(&ic[k], ic[k].x, ic[k].y);
        if (mode == DRAG) for (int k = 0; k < n; k++) if (ic[k].sel) draw_icon(&ic[k], ic[k].ax + ui_mx - bx, ic[k].ay + ui_my - by);
        if (mode == BAND && ui_mx >= 0) {
            int x0 = bx < ui_mx ? bx : ui_mx, y0 = by < ui_my ? by : ui_my, w = abs(ui_mx - bx) + 1, h = abs(ui_my - by) + 1;
            for (int y = y0 + 2; y < y0 + h - 2; y += 2) for (int x = x0 + 2 + (y & 2) / 2; x < x0 + w - 2; x += 4) pset(x, y, HBG);
            frame(x0, y0, w, h, PIC(WHITE));
            frame(x0 + 1, y0 + 1, w - 2, h - 2, PIC(BLACK));
        }
        ui = NULL;
        z_present(v);
        if (again) { e.type = EV_TICK; continue; }
        z_next(1500, &e);
    }
}
