/* Scribe: files and folders. */
#include "z16.h"
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

typedef struct { char name[256], from[600]; int dir, sel; long long size; time_t when; } Ent;
static Ent *ent;
static int n, cap, trash, view, order_by, hidden, off, cur = -1, anchor;
static char dir[1200], back[40][1200], say_[300];
static int nback;
static long say_until;
static Job job;
static char job_done[200];

static void say(const char *s) { snprintf(say_, sizeof say_, "%s", s); say_until = z_ms() + 5000; }
static char *full(int i, char *b, int c) { snprintf(b, c, "%s/%s", strcmp(dir, "/") ? dir : "", ent[i].name); return b; }

static int by(const void *a, const void *b) {
    const Ent *x = a, *y = b;
    if (x->dir != y->dir) return y->dir - x->dir;
    if (order_by == 1 && x->size != y->size) return x->size < y->size ? 1 : -1;
    if (order_by == 2 && x->when != y->when) return x->when < y->when ? 1 : -1;
    return strcasecmp(x->name, y->name);
}

static void load(int keep_sel) {
    char was[1][256] = { "" };
    static char sel[2000][256];
    int ns = 0;
    if (keep_sel) { for (int i = 0; i < n && ns < 2000; i++) if (ent[i].sel) strcpy(sel[ns++], ent[i].name); if (cur >= 0 && cur < n) strcpy(was[0], ent[cur].name); }
    n = 0;
    DIR *d = opendir(dir);
    struct dirent *e;
    struct stat s;
    char p[1500];
    while (d && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || (e->d_name[0] == '.' && !hidden && !trash)) continue;
        if (n == cap) ent = realloc(ent, sizeof *ent * (cap = cap * 2 + 128));
        Ent *t = &ent[n++];
        memset(t, 0, sizeof *t);
        snprintf(t->name, sizeof t->name, "%s", e->d_name);
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (stat(p, &s) && lstat(p, &s)) memset(&s, 0, sizeof s);
        t->dir = S_ISDIR(s.st_mode);
        t->size = s.st_size;
        t->when = s.st_mtime;
        if (trash) {
            snprintf(p, sizeof p, "%s/.local/share/Trash/info/%s.trashinfo", home_dir(), e->d_name);
            FILE *f = fopen(p, "r");
            char l[700];
            while (f && fgets(l, sizeof l, f)) if (!strncmp(l, "Path=", 5)) { l[strcspn(l, "\n")] = 0; snprintf(t->from, sizeof t->from, "%s", l + 5); }
            if (f) fclose(f);
        }
    }
    if (d) closedir(d);
    qsort(ent, n, sizeof *ent, by);
    cur = -1;
    for (int i = 0; i < n; i++) {
        for (int k = 0; k < ns; k++) if (!strcmp(ent[i].name, sel[k])) ent[i].sel = 1;
        if (was[0][0] && !strcmp(ent[i].name, was[0])) cur = i;
    }
}

static void go(const char *to, int remember) {
    char p[1200];
    struct stat s;
    if (remember && nback < 40) strcpy(back[nback++], trash ? "trash:" : dir);
    trash = !strcmp(to, "trash:");
    if (trash) snprintf(p, sizeof p, "%s/.local/share/Trash/files", home_dir());
    else if (to[0] == '~') snprintf(p, sizeof p, "%s%s", home_dir(), to + 1);
    else snprintf(p, sizeof p, "%s", to);
    if (!trash && (stat(p, &s) || !S_ISDIR(s.st_mode) || access(p, X_OK | R_OK))) {
        say(stat(p, &s) ? "There is no folder with that name." : "You're not allowed to look in there.");
        if (remember && nback) nback--;
        return;
    }
    strcpy(dir, p);
    if (strlen(dir) > 1 && dir[strlen(dir) - 1] == '/') dir[strlen(dir) - 1] = 0;
    off = 0;
    load(0);
}

static void up(void) {
    char p[1200], name[256];
    if (trash) { go("~", 1); return; }
    snprintf(p, sizeof p, "%s", dir);
    char *s = strrchr(p, '/');
    if (!s || !strcmp(p, "/")) return;
    snprintf(name, sizeof name, "%s", s + 1);
    if (s == p) s[1] = 0; else *s = 0;
    go(p, 1);
    for (int i = 0; i < n; i++) if (!strcmp(ent[i].name, name)) { ent[i].sel = 1; cur = i; }
}

static int selected(char **p, int max) {
    int k = 0;
    for (int i = 0; i < n && k < max; i++) if (ent[i].sel) { char b[1600]; p[k++] = strdup(full(i, b, sizeof b)); }
    return k;
}
static void free_all(char **p, int k) { while (k--) free(p[k]); }
static void none(void) { for (int i = 0; i < n; i++) ent[i].sel = 0; }

static void open_ent(int i) {
    char p[1600];
    if (trash) return;
    full(i, p, sizeof p);
    if (ent[i].dir) go(p, 1); else open_path(p);
}

static void to_trash(void) {
    char *p[2000];
    int k = selected(p, 2000), bad = 0;
    if (!k) return;
    if (trash) {
        if (ask("Trash", "trash", k == 1 ? "Delete this for good?" : "Delete these for good?", "Delete", "Keep", NULL) == 0)
            for (int i = 0; i < k; i++) {
                char *q = quote(p[i]), o[200];
                const char *b = strrchr(p[i], '/') + 1;
                char *r = quote(b);
                sh_out(o, sizeof o, "chmod -R u+w %s 2>/dev/null; rm -rf -- %s; rm -f \"$HOME/.local/share/Trash/info/\"%s.trashinfo", q, q, r);
                free(q); free(r);
            }
    } else {
        for (int i = 0; i < k; i++) bad += !file_trash(p[i]);
        play_sound("trash");
        char m[80];
        snprintf(m, sizeof m, bad ? "%d could not be moved to the trash." : "%d moved to the trash.", bad ? bad : k);
        say(m);
    }
    free_all(p, k);
    load(0);
}

static void restore(void) {
    int ok = 0;
    for (int i = 0; i < n; i++) if (ent[i].sel) {
        char p[1600], info[1200], par[700];
        full(i, p, sizeof p);
        const char *to = ent[i].from;
        if (!to[0] || !access(to, F_OK)) continue;
        snprintf(par, sizeof par, "%.*s", (int)(strrchr(to, '/') - to), to);
        const char *a[] = { "mkdir", "-p", "--", par, NULL }, *b[] = { "mv", "-n", "--", p, to, NULL };
        char o[300];
        run_wait(a, o, sizeof o);
        if (run_wait(b, o, sizeof o)) continue;
        snprintf(info, sizeof info, "%s/.local/share/Trash/info/%s.trashinfo", home_dir(), ent[i].name);
        remove(info);
        ok++;
    }
    say(ok ? "Put back where it was." : "That could not be put back.");
    load(0);
}

static void copy_cut(const char *how) { char *p[2000]; int k = selected(p, 2000); if (k) { file_clip(how, p, k); say(how[0] == 'c' ? "Copied. Go to a folder and paste." : "Cut. Go to a folder and paste."); } free_all(p, k); }
static void paste(const char *to) { char err[300]; int k = file_paste(to, err, sizeof err); if (k < 0) ask("Paste", "scribe", err, "OK", NULL, NULL); else { char m[60]; snprintf(m, sizeof m, "%d pasted.", k); say(m); } load(0); }

static void pack(void) {
    char *p[500], name[256];
    int k = selected(p, 500);
    if (!k) return;
    snprintf(name, sizeof name, "%.200s.zip", k == 1 ? strrchr(p[0], '/') + 1 : "Archive");
    if (ask_text("Pack", "Name (.zip, .tar.gz or .tar.zst):", name, sizeof name, 0) && name[0]) {
        char *c = malloc(400000), *o = c, *d = quote(dir), *q = quote(name);
        o += sprintf(o, "cd %s && if [ -e %s ]; then echo 'That name is taken.'; exit 1; fi; bsdtar -a -cf %s --", d, q, q);
        for (int i = 0; i < k; i++) { char *r = quote(strrchr(p[i], '/') + 1); if (o - c + strlen(r) < 390000) o += sprintf(o, " %s", r); free(r); }
        const char *a[] = { "sh", "-c", c, NULL };
        job_start(&job, a);
        snprintf(job_done, sizeof job_done, "Packed into %.150s.", name);
        free(c); free(d); free(q);
    }
    free_all(p, k);
}

static void unpack(int i) {
    char p[1600], b[300], c[5000];
    full(i, p, sizeof p);
    snprintf(b, sizeof b, "%.250s", ent[i].name);
    char *dot = strchr(b + 1, '.');
    if (dot) *dot = 0;
    char *q = quote(p), *d = quote(dir), *r = quote(b);
    snprintf(c, sizeof c, "cd %s && t=%s && k=2 && while [ -e \"$t\" ]; do t=%s\" $k\"; k=$((k+1)); done; mkdir \"$t\" && bsdtar -xf %s -C \"$t\"", d, r, r, q);
    const char *a[] = { "sh", "-c", c, NULL };
    job_start(&job, a);
    snprintf(job_done, sizeof job_done, "Unpacked into %.150s.", b);
    free(q); free(d); free(r);
}

static void menu(int i, int x, int y) {
    (void)x; (void)y;
    if (trash) {
        const Item m[] = { { .label = "Put back", .off = i < 0 }, { .label = "Delete for good", .off = i < 0 }, { .label = "-" }, { .label = "Empty the trash", .off = !n }, { NULL } };
        int k = popup_here(m);
        if (k == 0) restore();
        if (k == 1) to_trash();
        if (k == 3 && ask("Trash", "trash", "Delete everything in the trash for good?", "Delete", "Keep", NULL) == 0) { trash_empty(); play_sound("trash"); load(0); }
        return;
    }
    if (i < 0) {
        const Item sort[] = { { .label = "Name" }, { .label = "Size" }, { .label = "Date" }, { NULL } };
        const Item m[] = { { .label = "New folder" }, { .label = "New text" }, { .label = "Paste", .off = !file_clip_full(), .key = "Ctrl+V" }, { .label = "-" }, { .label = "Sort by", .sub = sort }, { .label = view ? "Show as icons" : "Show as a list" },
            { .label = hidden ? "Hide hidden files" : "Show hidden files" }, { .label = "Choose all", .key = "Ctrl+A" }, { .label = "-" }, { .label = "Open Shell here" }, { .label = "Put this folder on USB" }, { .label = "About this folder" }, { NULL } };
        int k = popup_here(m);
        char o[1500];
        if (k == 0 || k == 1) { if (!file_new(dir, k == 0, o, sizeof o)) say("Nothing was made."); load(0); }
        if (k == 2) paste(dir);
        if (k >= 500 && k < 503) { order_by = k - 500; load(1); }
        if (k == 5) { view = !view; conf_set("files-as-list", view ? "1" : "0"); off = 0; }
        if (k == 6) { hidden = !hidden; load(1); }
        if (k == 7) for (int j = 0; j < n; j++) ent[j].sel = 1;
        if (k == 9) { char *q = quote(dir), c[1400]; snprintf(c, sizeof c, "cd %s && exec zterm -T 'Ziggurat Shell'", q); launch(c); free(q); }
        if (k == 10) {
            char u[700];
            snprintf(u, sizeof u, "%s/USB", home_dir());
            if (access(u, F_OK)) ask("USB", "usb", "Plug a USB stick in first.", "OK", NULL, NULL);
            else if (ask_file("Copy to which folder?", u, sizeof u, 0, "/")) { char *p[1] = { dir }; file_clip("copy", p, 1); paste(u); }
        }
        if (k == 11) file_info(dir);
        return;
    }
    static const Item with[] = { { .label = "Nisaba (text)" }, { .label = "Pigment (paint)" }, { .label = "Seer (pictures)" }, { .label = "Lyre (music)" }, { .label = "Studio (programs)" }, { .label = "Seal (archives)" }, { .label = "Video player" }, { .label = "Firefox" }, { NULL } };
    static const char *const cmd[] = { "zigui nisaba", "zigui pigment", "zigui seer", "zigui lyre", "zigui studio", "zigui seal", "mpv --force-window=yes --", "web" };
    int arch = has_ext(ent[i].name, ARCHIVES), pic = has_ext(ent[i].name, PICTURES);
    const Item m[] = { { .label = "Open", .key = "Enter" }, { .label = "Open with", .sub = with, .off = ent[i].dir }, { .label = "-" }, { .label = "Copy", .key = "Ctrl+C" }, { .label = "Cut", .key = "Ctrl+X" }, { .label = "Paste into it", .off = !ent[i].dir || !file_clip_full() },
        { .label = "Rename", .key = "F2" }, { .label = "To the trash", .key = "Del" }, { .label = "-" }, { .label = "Pack (ZIP)" }, { .label = "Unpack here", .off = !arch }, { .label = "Use as wallpaper", .off = !pic }, { .label = "Send with Caravan", .off = ent[i].dir }, { .label = "-" }, { .label = "About this file" }, { NULL } };
    int k = popup_here(m);
    char p[1600];
    full(i, p, sizeof p);
    char *q = quote(p), c[1800];
    if (k == 0) open_ent(i);
    if (k >= 200 && k < 208) { snprintf(c, sizeof c, "%s %s", cmd[k - 200], q); launch(c); }
    if (k == 3 || k == 4) copy_cut(k == 3 ? "copy" : "move");
    if (k == 5) paste(p);
    if (k == 6) { file_rename(p); load(0); }
    if (k == 7) to_trash();
    if (k == 9) pack();
    if (k == 10) unpack(i);
    if (k == 11) { conf_set("wallpaper", p); settings_changed(); }
    if (k == 12) { snprintf(c, sizeof c, "zigui caravan %s", q); launch(c); }
    if (k == 14) file_info(p);
    free(q);
}

int scribe_main(int argc, char **argv) {
    enum { SIDE = 108, TOPH = 36, CW = 96, CH = 60, RH = 13 };
    static const char *const places[][3] = { { "Home", "", "home" }, { "Desktop", "/Desktop", "screen" }, { "Documents", "/Documents", "nisaba" }, { "Downloads", "/Downloads", "market" }, { "Music", "/Music", "audio" }, { "Pictures", "/Pictures", "picture" }, { "Videos", "/Videos", "video" } };
    snprintf(dir, sizeof dir, "%s", home_dir());
    view = conf_int("files-as-list", 0);
    if (argc > 1 && argv[1][0]) { char p[1200]; if (strcmp(argv[1], "trash:") && full_path(argv[1], p, sizeof p)) go(p, 0); else go(argv[1], 0); } else load(0);
    Win *v = z_app("scribe", "Scribe", "scribe", 520, 330, 0);
    char title[1300] = "", pick[60] = "";
    long pick_t = 0;
    Field at;
    int typing = 0, band = 0, bx = 0, by_ = 0, drag = 0;
    time_t seen = 0;
    Ev e = { .type = EV_TICK };
    for (;;) {
        int W = v->w, H = v->h, act = 0, ax = SIDE + 2, aw = W - ax - 10, ah = H - TOPH - 14, cols = view ? 1 : aw / CW, target = -1, side = -1;
        if (cols < 1) cols = 1;
        int rh = view ? RH : CH, rows = ah / rh, lines = (n + cols - 1) / cols;
        struct stat ds;
        if (!stat(dir, &ds) && ds.st_mtime != seen) { if (seen) load(1); seen = ds.st_mtime; }
        if (job.state == JOB_DONE) { if (job.code) { char *t = strrchr(job.out, '\n'); if (t && !t[1]) *t = 0; ask("Archive", "seal", job.out[0] ? job.out : "That didn't work.", "OK", NULL, NULL); } else say(job_done); job.state = JOB_IDLE; load(1); }
        zg = v;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        /* files */
        if (e.type == EV_WHEEL && over(ax, TOPH, W - ax, ah)) off -= e.button * (view ? 3 : 1);
        if (off > lines - rows) off = lines - rows;
        if (off < 0) off = 0;
        int x0 = bx < ui_mx ? bx : ui_mx, y0 = by_ < ui_my ? by_ : ui_my, x1 = bx + ui_mx - x0, y1 = by_ + ui_my - y0;
        if (e.type == EV_DOWN && e.button == 1 && over(ax, TOPH, aw, ah)) { bx = e.x; by_ = e.y; band = 1; drag = 0; typing = 0; }
        int hit_i = -1;
        for (int i = off * cols; i < n && i / cols - off < rows + 1; i++) {
            int x = ax + i % cols * CW, y = TOPH + (i / cols - off) * rh, w = view ? aw : CW;
            if (y + rh > TOPH + ah + (view ? 0 : 10)) continue;
            Ent *t = &ent[i];
            int in = view ? over(x, y, w, rh) : over(x + 6, y, w - 12, rh - 2);
            if (in) hit_i = i;
            if (band == 1 && !drag && e.type == EV_MOVE && !(view && bx < ax + 200)) t->sel = view ? y < y1 && y + rh > y0 : x + 12 < x1 && x + w - 12 > x0 && y < y1 && y + rh - 6 > y0;
            char p[1600];
            full(i, p, sizeof p);
            const char *ic = file_icon(p, t->dir);
            int s = t->sel || (drag && in && t->dir);
            if (view) {
                if (s) rect(x, y, w, rh, HBG);
                rect(x + 3, y + 3, 7, 7, t->dir ? PIC(YELLOW) : has_ext(p, PICTURES) ? PIC(LCYAN) : has_ext(p, SOUNDS) ? PIC(LPURPLE) : PIC(LGRAY));
                frame(x + 3, y + 3, 7, 7, PIC(t->dir ? BROWN : DGRAY));
                int nc = (w - 210) / 8;
                char b[60], sz[40];
                textn(x + 16, y + 3, t->name, nc, s ? HFG : t->dir ? RED : BLUE, CLEAR);
                text_right(x + w - 134, y + 3, t->dir ? "folder" : size_text(t->size, sz), s ? HFG : DGRAY);
                strftime(b, sizeof b, "%d %b %y %H:%M", localtime(&t->when));
                text_right(x + w - 2, y + 3, b, s ? HFG : DGRAY);
            } else {
                if (s) shade(x + 8, y, CW - 16, CH - 4, HBG);
                icon_big(x + CW / 2 - 16, y + 2, ic, 2);
                char a[60] = "", b[60] = "";
                const char *q = t->name;
                int k = 0, l = ulen(q);
                for (; *q && k < 11; k++) { const char *r = q; utf8_next(&q); strncat(a, r, q - r); }
                snprintf(b, sizeof b, "%.50s", q);
                int l1 = k, l2 = l - k > 11 ? 11 : l - k;
                if (s) { rect(x + CW / 2 - l1 * 4 - 1, y + 36, l1 * 8 + 2, 10, HBG); if (l2) rect(x + CW / 2 - l2 * 4 - 1, y + 45, l2 * 8 + 2, 10, HBG); }
                text(x + CW / 2 - l1 * 4, y + 37, a, s ? HFG : BLUE, CLEAR);
                if (l2) textn(x + CW / 2 - l2 * 4, y + 46, b, 11, s ? HFG : BLUE, CLEAR);
            }
        }
        if (!n) text(ax + 10, TOPH + 8, trash ? "The trash is empty." : access(dir, R_OK) ? "This folder can't be opened." : "Nothing in here yet.", DGRAY, CLEAR);
        if (band && !drag && e.type != EV_UP && ui_mx >= 0 && abs(ui_mx - bx) + abs(ui_my - by_) > 3 && hit_i < 0 + (band == 1 ? 1 << 20 : 0)) frame(x0, y0, x1 - x0 + 1, y1 - y0 + 1, RED);
        vscroll(W - 9, TOPH, ah, lines, rows, &off);
        /* the row of buttons and the address */
        rect(0, 0, W, TOPH - 2, WHITE);
        int x = 4;
        if (tool(&x, 2, "◄", nback ? BLUE : LGRAY)) act = 1;
        if (tool(&x, 2, "▲", BLUE)) act = 2;
        if (!trash) { if (tool(&x, 2, "New folder", PURPLE)) act = 3; if (tool(&x, 2, view ? "Icons" : "List", CYAN)) act = 4; if (tool(&x, 2, "Paste", file_clip_full() ? GREEN : LGRAY)) act = 5; }
        else { if (tool(&x, 2, "Put back", GREEN)) act = 6; if (tool(&x, 2, "Empty the trash", n ? RED : LGRAY)) act = 7; }
        if (!typing) { char s[1300]; int hl = strlen(home_dir()); snprintf(s, sizeof s, "%s%s", trash ? "Trash" : !strncmp(dir, home_dir(), hl) ? "Home" : "", trash ? "" : !strncmp(dir, home_dir(), hl) ? dir + hl : dir); field_set(&at, s); }
        field_draw(&at, 4, 18, W - 8, typing, 0);
        if (hit(4, 18, W - 8, 14) && !typing) { typing = 1; field_set(&at, trash ? home_dir() : dir); at.all = 1; }
        /* places */
        rect(0, TOPH - 2, W, 1, BLUE);
        rect(SIDE, TOPH - 2, 1, H - TOPH - 10, BLUE);
        int y = TOPH + 2;
        char pl[12][700];
        int np = 0;
        for (int i = 0; i < 8; i++) {
            char p[700];
            if (i < 7) { snprintf(p, sizeof p, "%s%s", home_dir(), places[i][1]); if (access(p, F_OK)) continue; } else strcpy(p, "trash:");
            int h = over(2, y, SIDE - 4, 18), on = i < 7 ? !trash && !strcmp(p, dir) : trash;
            if (h || on) rect(2, y, SIDE - 3, 18, h ? HBG : LGRAY);
            icon(4, y + 1, i < 7 ? places[i][2] : "trash");
            textn(22, y + 5, i < 7 ? places[i][0] : "Trash", 10, h ? HFG : BLUE, CLEAR);
            if (h) side = np;
            strcpy(pl[np++], p);
            y += 19;
        }
        char ud[700];
        snprintf(ud, sizeof ud, "%s/USB", home_dir());
        DIR *u = opendir(ud);
        struct dirent *de;
        while (u && (de = readdir(u)) && np < 12 && y < H - 34) {
            if (de->d_name[0] == '.') continue;
            snprintf(pl[np], 700, "%s/%s", ud, de->d_name);
            int h = over(2, y, SIDE - 4, 18), on = !strcmp(pl[np], dir);
            if (h || on) rect(2, y, SIDE - 3, 18, h ? HBG : LGRAY);
            icon(4, y + 1, "usb");
            textn(22, y + 5, de->d_name, 10, h ? HFG : BLUE, CLEAR);
            if (h) side = np;
            if (hit2(2, y, SIDE - 4, 18)) { static const Item m[] = { { .label = "Open" }, { .label = "Eject" }, { NULL } }; int k = popup_here(m); if (k == 0) go(pl[np], 1); if (k == 1) { char *q = quote(pl[np]), c[800]; if (!strncmp(dir, pl[np], strlen(pl[np]))) go("~", 0); snprintf(c, sizeof c, "ziggurat-eject %s", q); launch(c); free(q); } side = -1; e.type = EV_TICK; }
            np++;
            y += 19;
        }
        if (u) closedir(u);
        /* bottom line */
        int ns = 0;
        long long total = 0;
        for (int i = 0; i < n; i++) if (ent[i].sel) { ns++; total += ent[i].size; }
        rect(0, H - 13, W, 13, BLUE);
        char b[400], sz[40], fr[40];
        struct statvfs fs;
        if (job.state == JOB_RUNNING) snprintf(b, sizeof b, "Working on the archive %.*s", (int)(z_ms() / 300 % 4), "...");
        else if (say_until > z_ms()) snprintf(b, sizeof b, "%s", say_);
        else if (ns) snprintf(b, sizeof b, "%d of %d chosen, %s", ns, n, size_text(total, sz));
        else snprintf(b, sizeof b, "%d item%s", n, n == 1 ? "" : "s");
        textn(6, H - 10, b, (W - 150) / 8, WHITE, CLEAR);
        if (!statvfs(dir, &fs)) { snprintf(b, sizeof b, "%s free", size_text((double)fs.f_bavail * fs.f_frsize, fr)); text_right(W - 6, H - 10, b, WHITE); }
        if (drag && ui_mx >= 0) { char m[40]; snprintf(m, sizeof m, "%d item%s", ns, ns == 1 ? "" : "s"); rect(ui_mx + 6, ui_my + 6, ulen(m) * 8 + 6, 12, HBG); text(ui_mx + 9, ui_my + 8, m, HFG, CLEAR); }
        z_present(v);
        snprintf(b, sizeof b, "Scribe  %.200s", trash ? "Trash" : !strcmp(dir, home_dir()) ? "Home" : !strcmp(dir, "/") ? "Whole system" : strrchr(dir, '/') + 1);
        if (strcmp(b, title)) { z_title(v, b); strcpy(title, b); }

        /* mouse */
        if (e.type == EV_DOWN && over(ax, TOPH, aw, ah)) {
            if (hit_i >= 0) {
                Ent *t = &ent[hit_i];
                if (e.button == 1 && dblclick()) { band = 0; open_ent(hit_i); e.type = EV_TICK; continue; }
                if (e.button == 1 && CTRL(&e)) t->sel = !t->sel;
                else if (e.button == 1 && SHIFT(&e) && cur >= 0) { none(); for (int i = anchor < hit_i ? anchor : hit_i; i <= (anchor < hit_i ? hit_i : anchor); i++) ent[i].sel = 1; }
                else if (!t->sel) { none(); t->sel = 1; }
                if (!SHIFT(&e)) anchor = hit_i;
                cur = hit_i;
                band = e.button == 1 ? 2 : 0;           /* 2: on a file, so moving means dragging it */
            } else if (!CTRL(&e)) { none(); cur = -1; }
            if (e.button == 3) { band = 0; e.type = EV_TICK; zg = v; menu(hit_i, ui_mx, ui_my); continue; }
            e.type = EV_TICK;
            continue;
        }
        if (e.type == EV_MOVE && band == 2 && !trash && abs(e.x - bx) + abs(e.y - by_) > 5) drag = 1;
        if (e.type == EV_UP && e.button == 1) {
            if (drag) {
                target = hit_i >= 0 && ent[hit_i].dir && !ent[hit_i].sel ? hit_i : -1;
                char to[1600] = "";
                if (target >= 0) full(target, to, sizeof to); else if (side >= 0) strcpy(to, pl[side]);
                if (!strcmp(to, "trash:")) to_trash();
                else if (to[0] && strcmp(to, dir)) { copy_cut(CTRL(&e) || strstr(to, "/USB/") ? "copy" : "move"); paste(to); }
            } else if (band == 2 && hit_i >= 0 && !CTRL(&e) && !SHIFT(&e)) { none(); ent[hit_i].sel = 1; }
            band = drag = 0;
            e.type = EV_TICK;
            continue;
        }
        if (e.type == EV_DOWN && e.button == 1 && side >= 0) { char p[700]; strcpy(p, pl[side]); go(p, 1); }
        if (e.type == EV_KEY && typing) {
            if (e.key == XK_Return) { typing = 0; go(at.s, 1); } else if (e.key == XK_Escape) typing = 0; else field_key(&at, &e);
            e.type = EV_TICK;
            continue;
        }
        if (e.type == EV_KEY) {
            KeySym k = e.key;
            int step = k == XK_Right ? 1 : k == XK_Left ? -1 : k == XK_Down ? cols : k == XK_Up ? -cols : k == XK_Next ? cols * rows : k == XK_Prior ? -cols * rows : k == XK_Home ? -n : k == XK_End ? n : 0;
            if (ALT(&e) && k == XK_Up) up();
            else if (ALT(&e) && k == XK_Left) act = 1;
            else if (step && n) { cur = cur < 0 ? 0 : cur + step; cur = cur < 0 ? 0 : cur >= n ? n - 1 : cur; if (!SHIFT(&e)) { none(); anchor = cur; } for (int i = anchor < cur ? anchor : cur; i <= (anchor < cur ? cur : anchor); i++) ent[i].sel = 1; if (cur / cols < off) off = cur / cols; if (cur / cols >= off + rows) off = cur / cols - rows + 1; }
            else if (k == XK_Return && cur >= 0 && cur < n) open_ent(cur);
            else if (k == XK_BackSpace) up();
            else if (k == XK_Delete) to_trash();
            else if (k == XK_F2 && cur >= 0) { char p[1600]; file_rename(full(cur, p, sizeof p)); load(0); }
            else if (k == XK_F5) load(1);
            else if (k == XK_Escape) none();
            else if (CTRL(&e) && k == XK_a) { for (int i = 0; i < n; i++) ent[i].sel = 1; }
            else if (CTRL(&e) && k == XK_c) copy_cut("copy");
            else if (CTRL(&e) && k == XK_x) copy_cut("move");
            else if (CTRL(&e) && k == XK_v) paste(dir);
            else if (CTRL(&e) && k == XK_h) { hidden = !hidden; load(1); }
            else if (CTRL(&e) && k == XK_l) { typing = 1; field_set(&at, dir); at.all = 1; }
            else if (CTRL(&e) && (k == XK_q || k == XK_w)) return 0;
            else if (e.text[0]) {                       /* jump to a name by typing it */
                if (z_ms() - pick_t > 1200) pick[0] = 0;
                pick_t = z_ms();
                if (strlen(pick) + 8 < sizeof pick) strcat(pick, e.text);
                for (int i = 0; i < n; i++) if (!strncasecmp(ent[i].name, pick, strlen(pick))) { none(); ent[cur = anchor = i].sel = 1; if (i / cols < off || i / cols >= off + rows) off = i / cols; break; }
            }
            if (act == 0) { e.type = EV_TICK; continue; }
        }
        if (e.type == EV_CLOSE) return 0;
        if (act == 1 && nback) { char p[1200]; strcpy(p, back[--nback]); go(p, 0); }
        if (act == 2) up();
        if (act == 3) { char o[1500]; file_new(dir, 1, o, sizeof o); load(0); }
        if (act == 4) { view = !view; conf_set("files-as-list", view ? "1" : "0"); off = 0; }
        if (act == 5 && file_clip_full()) paste(dir);
        if (act == 6) restore();
        if (act == 7 && n && ask("Trash", "trash", "Delete everything in the trash for good?", "Delete", "Keep", NULL) == 0) { trash_empty(); play_sound("trash"); load(0); }
        if (act || (e.type == EV_DOWN && side >= 0)) { e.type = EV_TICK; continue; }
        ui = NULL;
        z_next(job.state == JOB_RUNNING ? 200 : 1000, &e);
    }
}
