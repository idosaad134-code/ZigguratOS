/* Talking to the window manager, and to files: things several parts need. */
#include "z16.h"
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <X11/Xatom.h>

Atom A(const char *n) { return XInternAtom(zd, n, False); }

void *wm_prop(Window w, Atom a, Atom type, unsigned long *n) {
    Atom rt;
    int rf;
    unsigned long left;
    unsigned char *d = NULL;
    *n = 0;
    if (XGetWindowProperty(zd, w, a, 0, 2048, False, type, &rt, &rf, n, &left, &d) != Success) return NULL;
    if (!*n && d) { XFree(d); d = NULL; }
    return d;
}

int wm_has(Window w, const char *p, const char *v) {
    unsigned long n;
    Atom *a = wm_prop(w, A(p), XA_ATOM, &n), want = A(v);
    int yes = 0;
    for (unsigned long i = 0; a && i < n; i++) yes |= a[i] == want;
    if (a) XFree(a);
    return yes;
}

long wm_number(Window w, const char *p, long def) {
    unsigned long n;
    long *v = wm_prop(w, A(p), XA_CARDINAL, &n), r = v ? v[0] : def;
    if (v) XFree(v);
    return r;
}

void wm_tell(Window w, const char *type, long a, long b, long c, long d, long e) {
    XEvent x = { 0 };
    x.xclient.type = ClientMessage;
    x.xclient.window = w;
    x.xclient.message_type = A(type);
    x.xclient.format = 32;
    long v[5] = { a, b, c, d, e };
    memcpy(x.xclient.data.l, v, sizeof v);
    XSendEvent(zd, zroot, False, SubstructureRedirectMask | SubstructureNotifyMask, &x);
}

Window wm_active(void) {
    unsigned long n;
    Window *w = wm_prop(zroot, A("_NET_ACTIVE_WINDOW"), XA_WINDOW, &n), r = w ? w[0] : 0;
    if (w) XFree(w);
    return r;
}

int wm_tasks(Task *t, int max) {
    unsigned long n, m;
    Window *w = wm_prop(zroot, A("_NET_CLIENT_LIST"), XA_WINDOW, &n);
    int k = 0;
    for (unsigned long i = 0; w && i < n && k < max; i++) {
        if (wm_has(w[i], "_NET_WM_STATE", "_NET_WM_STATE_SKIP_TASKBAR") || wm_has(w[i], "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_DOCK")
            || wm_has(w[i], "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_DESKTOP")) continue;
        Task *q = &t[k++];
        q->w = w[i];
        char *s = wm_prop(w[i], A("_NET_WM_NAME"), A("UTF8_STRING"), &m);
        if (!s) s = wm_prop(w[i], XA_WM_NAME, XA_STRING, &m);
        snprintf(q->title, sizeof q->title, "%s", s ? s : "Window");
        if (s) XFree(s);
        q->desk = wm_number(w[i], "_NET_WM_DESKTOP", 0);
        q->hidden = wm_has(w[i], "_NET_WM_STATE", "_NET_WM_STATE_HIDDEN");
        XWindowAttributes at;
        Window c;
        long *f = wm_prop(w[i], A("_NET_FRAME_EXTENTS"), XA_CARDINAL, &m), l = 0, r = 0, u = 0, b = 0;
        if (f && m >= 4) { l = f[0]; r = f[1]; u = f[2]; b = f[3]; }
        if (f) XFree(f);
        q->x = q->y = q->ww = q->hh = 0;
        if (XGetWindowAttributes(zd, w[i], &at)) {
            XTranslateCoordinates(zd, w[i], zroot, 0, 0, &q->x, &q->y, &c);
            q->x -= l; q->y -= u; q->ww = at.width + l + r; q->hh = at.height + u + b;
        }
    }
    if (w) XFree(w);
    return k;
}

/* ------------------------------------------------------------- files */
const char *const PICTURES = ".png.jpg.jpeg.gif.bmp.webp.tif.tiff.xpm.ppm.ico.", *const SOUNDS = ".mp3.ogg.opus.flac.wav.m4a.aac.wma.mid.",
    *const VIDEOS = ".mp4.mkv.webm.avi.mov.mpg.mpeg.m4v.ogv.", *const ARCHIVES = ".zip.tar.gz.tgz.xz.txz.bz2.tbz.zst.7z.rar.iso.cpio.deb.";

int has_ext(const char *name, const char *list) {
    const char *d = strrchr(name, '.');
    char low[20] = "";
    if (!d || strlen(d) < 2 || strlen(d) > 10) return 0;
    int i = 0;
    for (; d[i]; i++) low[i] = tolower((unsigned char)d[i]);
    low[i] = '.';
    low[i + 1] = 0;
    return strstr(list, low) != NULL;
}

const char *file_icon(const char *p, int dir) {
    if (dir) return !strcmp(p, home_dir()) ? "home" : strstr(p, "/USB/") ? "usb" : "scribe";
    if (has_ext(p, PICTURES)) return "picture";
    if (has_ext(p, SOUNDS)) return "audio";
    if (has_ext(p, VIDEOS)) return "video";
    if (has_ext(p, ARCHIVES)) return "seal";
    if (has_ext(p, ".zs.")) return "studio";
    if (has_ext(p, ".ur.")) return "game";
    if (has_ext(p, ".zpk.")) return "market";
    if (has_ext(p, ".html.htm.pdf.")) return "web";
    if (has_ext(p, ".txt.md.log.csv.ini.conf.c.h.py.sh.js.css.json.xml.")) return "nisaba";
    return "tablet";
}

const char *file_kind(const char *p, int dir) {
    if (dir) return "Folder";
    if (has_ext(p, PICTURES)) return "Picture";
    if (has_ext(p, SOUNDS)) return "Music";
    if (has_ext(p, VIDEOS)) return "Video";
    if (has_ext(p, ARCHIVES)) return "Archive";
    if (has_ext(p, ".zs.")) return "Ziggurat Script program";
    if (has_ext(p, ".ur.")) return "Ur Maker game";
    if (has_ext(p, ".zpk.")) return "Tablet Market package";
    if (has_ext(p, ".html.htm.")) return "Web page";
    if (has_ext(p, ".pdf.")) return "PDF document";
    if (has_ext(p, ".txt.md.log.csv.ini.conf.c.h.py.sh.js.css.json.xml.")) return "Text";
    return "File";
}

static void trash_dir(char *b, int cap, const char *sub) {
    snprintf(b, cap, "%s/.local/share/Trash", home_dir());
    char c[600];
    snprintf(c, sizeof c, "mkdir -p '%s/files' '%s/info'", b, b);
    if (system(c)) {}
    snprintf(b + strlen(b), cap - strlen(b), "/%s", sub);
}

int file_trash(const char *path) {
    char d[512], to[1200], info[1200], when[40], o[300];
    const char *base = strrchr(path, '/');
    if (!base || !base[1]) return 0;
    base++;
    trash_dir(d, sizeof d, "files");
    snprintf(to, sizeof to, "%s/%s", d, base);
    for (int i = 2; !access(to, F_OK); i++) snprintf(to, sizeof to, "%s/%s.%d", d, base, i);
    trash_dir(d, sizeof d, "info");
    snprintf(info, sizeof info, "%s/%s.trashinfo", d, strrchr(to, '/') + 1);
    time_t t = time(NULL);
    strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%S", localtime(&t));
    FILE *f = fopen(info, "w");
    if (!f) return 0;
    fprintf(f, "[Trash Info]\nPath=%s\nDeletionDate=%s\n", path, when);
    fclose(f);
    if (!rename(path, to)) return 1;
    const char *a[] = { "mv", "--", path, to, NULL };       /* from another disk */
    if (run_wait(a, o, sizeof o)) { remove(info); return 0; }
    return 1;
}

int trash_count(void) {
    char d[512];
    snprintf(d, sizeof d, "%s/.local/share/Trash/files", home_dir());
    DIR *q = opendir(d);
    struct dirent *e;
    int n = 0;
    while (q && (e = readdir(q))) n += e->d_name[0] != '.' || (e->d_name[1] && strcmp(e->d_name, ".."));
    if (q) closedir(q);
    return n;
}

void trash_empty(void) {
    char o[200];
    sh_out(o, sizeof o, "cd \"$HOME/.local/share/Trash\" 2>/dev/null && find files info -mindepth 1 -delete");
}

static void clip_name(char *b, int cap) {
    const char *r = getenv("XDG_RUNTIME_DIR");
    snprintf(b, cap, "%s/ziggurat-files", r ? r : "/tmp");
}

void file_clip(const char *how, char *const *p, int n) {
    char b[300];
    clip_name(b, sizeof b);
    FILE *f = fopen(b, "w");
    if (!f) return;
    fprintf(f, "%s\n", how);
    for (int i = 0; i < n; i++) fprintf(f, "%s\n", p[i]);
    fclose(f);
}

int file_clip_full(void) { char b[300]; clip_name(b, sizeof b); return !access(b, F_OK); }

/* Never writes over anything: a second "song.mp3" becomes "song 2.mp3". */
static void free_name(const char *folder, const char *name, char *out, int cap) {
    snprintf(out, cap, "%s/%s", folder, name);
    const char *dot = strrchr(name, '.');
    int stem = dot && dot != name ? dot - name : (int)strlen(name);
    for (int i = 2; !access(out, F_OK); i++) snprintf(out, cap, "%s/%.*s %d%s", folder, stem, name, i, name + stem);
}

int file_paste(const char *folder, char *err, int cap) {
    char b[300], l[1200], to[1500];
    int n = 0, move, bad = 0;
    clip_name(b, sizeof b);
    FILE *f = fopen(b, "r");
    if (cap) err[0] = 0;
    if (!f) return 0;
    if (!fgets(l, sizeof l, f)) l[0] = 0;
    move = !strncmp(l, "move", 4);
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\n")] = 0;
        const char *base = strrchr(l, '/');
        size_t k = strlen(l);
        if (!base) continue;
        if (!strncmp(folder, l, k) && (folder[k] == '/' || !folder[k])) { snprintf(err, cap, "A folder can't go inside itself."); bad = 1; continue; }
        char at[1200];
        snprintf(at, sizeof at, "%.*s", (int)(base - l), l);
        if (move && !strcmp(at, folder)) continue;
        free_name(folder, base + 1, to, sizeof to);
        const char *a[] = { move ? "mv" : "cp", move ? "-n" : "-a", "--", l, to, NULL };
        if (move && !rename(l, to)) { n++; continue; }
        if (run_wait(a, err, cap)) { bad = 1; char *q = strrchr(err, ':'); if (q) memmove(err, q + 2 > err + strlen(err) ? q : q + 2, strlen(q)); err[strcspn(err, "\n")] = 0; } else n++;
    }
    fclose(f);
    if (move) remove(b);
    return bad ? -1 : n;
}

int file_new(const char *folder, int dir, char *path, int cap) {
    char name[200] = "";
    if (!ask_text(dir ? "New folder" : "New text", "Name:", name, sizeof name, 0) || !name[0]) return 0;
    for (char *p = name; *p; p++) if (*p == '/') *p = '-';
    if (!dir && !strrchr(name, '.')) strncat(name, ".txt", sizeof name - strlen(name) - 1);
    free_name(folder, name, path, cap);
    if (dir) return !mkdir(path, 0755);
    FILE *f = fopen(path, "w");
    if (f) fclose(f);
    return f != NULL;
}

int file_rename(const char *path) {
    char name[256], to[1500];
    const char *b = strrchr(path, '/');
    snprintf(name, sizeof name, "%s", b + 1);
    if (!ask_text("New name", "Call it:", name, sizeof name, 0) || !name[0] || !strcmp(name, b + 1)) return 0;
    for (char *p = name; *p; p++) if (*p == '/') *p = '-';
    snprintf(to, sizeof to, "%.*s/%s", (int)(b - path), path, name);
    if (!access(to, F_OK)) { ask("New name", "scribe", "Something with that name is already here.", "OK", NULL, NULL); return 0; }
    if (rename(path, to)) { ask("New name", "scribe", "That name can't be used here.", "OK", NULL, NULL); return 0; }
    return 1;
}

void file_info(const char *path) {
    struct stat s;
    char m[1500], sz[40], when[60], o[200] = "";
    if (stat(path, &s)) return;
    double n = s.st_size;
    if (S_ISDIR(s.st_mode)) { char *q = quote(path); sh_out(o, sizeof o, "timeout 5 du -sb %s 2>/dev/null | cut -f1; find %s -type f 2>/dev/null | head -100000 | wc -l", q, q); free(q); n = atof(o); }
    strftime(when, sizeof when, "%A %d %B %Y, %H:%M", localtime(&s.st_mtime));
    char *files = strchr(o, '\n');
    snprintf(m, sizeof m, "%s\n\nKind: %s\nSize: %s\n%s%s%sChanged: %s\nIn: %.*s", strrchr(path, '/') + 1, file_kind(path, S_ISDIR(s.st_mode)), size_text(n, sz),
             files ? "Files inside: " : "", files ? files + 1 : "", "", when, (int)(strrchr(path, '/') - path), path);
    ask("About this file", file_icon(path, S_ISDIR(s.st_mode)), m, "OK", NULL, NULL);
}

/* ------------------------------------------------------------- the monitor */
int screen_modes(char list[][24], int max, int *now) {
    static char o[32768];
    const char *a[] = { "xrandr", "--current", NULL };
    int n = 0, in = 0;
    char *ctx;
    *now = -1;
    if (run_wait(a, o, sizeof o)) return 0;
    int prim = strstr(o, " connected primary") != NULL;
    for (char *l = strtok_r(o, "\n", &ctx); l; l = strtok_r(NULL, "\n", &ctx)) {
        if (l[0] != ' ') { if (in) break; in = strstr(l, prim ? " connected primary" : " connected") != NULL; continue; }
        if (!in) continue;
        char m[24];
        if (sscanf(l, " %23s", m) != 1 || !isdigit((unsigned char)m[0]) || strchr(m, 'i')) continue;
        int w = 0, h = 0, i;
        if (sscanf(m, "%dx%d", &w, &h) != 2 || w < 800 || h < 600) continue;
        snprintf(m, sizeof m, "%dx%d", w, h);
        for (i = 0; i < n && strcmp(list[i], m); i++) {}
        if (i == n && n < max) strcpy(list[n++], m);
        if (strchr(l, '*') && i < max) *now = i;
    }
    return n;
}
