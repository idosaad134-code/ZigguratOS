/* Seal: looks into ZIP and TAR files, unpacks them and makes new ones. */
#include "z16.h"
#include <sys/stat.h>
#include <unistd.h>

typedef struct { char *name; long long size; int sel; } Part;
static Part *part;
static int n;
static char path[1200], note[300];
static Job job;
static int doing;

static void load(void) {
    static char *out;
    char *q = quote(path), *ctx;
    while (n) free(part[--n].name);
    if (!out) out = malloc(4 << 20);
    int bad = sh_out(out, 4 << 20, "timeout 60 bsdtar -tvf %s", q);
    free(q);
    for (char *l = strtok_r(out, "\n", &ctx); l && !bad; l = strtok_r(NULL, "\n", &ctx)) {
        /* drwxr-xr-x  0 user group 0 Dec 30 10:00 name */
        long long size = 0;
        int at = 0;
        char *p = l;
        if (sscanf(l, "%*s %*s %*s %*s %lld %*s %*s %*s %n", &size, &at) < 1 || !at) continue;
        p = l + at;
        if (n % 256 == 0) part = realloc(part, sizeof *part * (n + 256));
        part[n++] = (Part){ strdup(p), size, 0 };
    }
    if (bad) snprintf(note, sizeof note, "This file can't be opened as an archive.");
    else note[0] = 0;
}

static void unpack(const char *to, int some) {
    char *q = quote(path), *d = quote(to), *c = malloc(1 << 20), *o = c;
    o += sprintf(o, "mkdir -p %s && bsdtar -xf %s -C %s", d, q, d);
    if (some) { o += sprintf(o, " --"); for (int i = 0; i < n; i++) if (part[i].sel && o - c < (1 << 20) - 3000) { char *r = quote(part[i].name); o += sprintf(o, " %s", r); free(r); } }
    const char *a[] = { "sh", "-c", c, NULL };
    job_start(&job, a);
    doing = 1;
    free(q); free(d); free(c);
}

static void make_new(void) {
    char from[1200], to[1200];
    snprintf(from, sizeof from, "%s", home_dir());
    if (!ask_file("Which folder do you want to pack?", from, sizeof from, 0, "/")) return;
    const char *b = strrchr(from, '/');
    snprintf(to, sizeof to, "%.*s%.200s.zip", (int)(b - from + 1), from, b + 1);
    if (!ask_file("Save the archive as (.zip .tar.gz .tar.zst .7z)", to, sizeof to, 1, "")) return;
    char *q = quote(to), *d = quote(from), c[5000];
    snprintf(c, sizeof c, "cd %s/.. && bsdtar -a -cf %s --exclude=%s -- \"$(basename %s)\"", d, q, q, d);
    const char *a[] = { "sh", "-c", c, NULL };
    job_start(&job, a);
    snprintf(path, sizeof path, "%s", to);
    doing = 2;
    free(q); free(d);
}

int seal_main(int argc, char **argv) {
    z_init();
    if (argc > 1 && full_path(argv[1], path, sizeof path)) load();
    Win *v = z_app("seal", "Seal", "seal", 440, 280, 0);
    int off = 0, cur = -1;
    char to[1200] = "", t[300], was[300] = "";
    Ev e = { .type = EV_TICK };
    for (;;) {
        int W = v->w, H = v->h, act = 0, rows = (H - 34) / 12, ns = 0, x = 4;
        if (job.state == JOB_DONE) {
            char *s = strrchr(job.out, '\n');
            if (s && !s[1]) *s = 0;
            if (job.code) ask("Seal", "seal", job.out[0] ? job.out : "That didn't work.", "OK", NULL, NULL);
            else if (doing == 1) { snprintf(note, sizeof note, "Unpacked."); char *q = quote(to), c[1300]; snprintf(c, sizeof c, "zigui scribe %s", q); launch(c); free(q); }
            else { load(); snprintf(note, sizeof note, "Archive made."); }
            job.state = JOB_IDLE;
        }
        for (int i = 0; i < n; i++) ns += part[i].sel;
        zg = v;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        if (tool(&x, 2, "Open", BLUE)) act = 1;
        if (tool(&x, 2, "Unpack all", n ? GREEN : LGRAY)) act = 2;
        if (tool(&x, 2, "Unpack chosen", ns ? GREEN : LGRAY)) act = 3;
        if (tool(&x, 2, "Pack a folder", PURPLE)) act = 4;
        rect(0, 17, W, 1, BLUE);
        if (e.type == EV_WHEEL) off -= e.button * 3;
        if (off > n - rows) off = n - rows;
        if (off < 0) off = 0;
        for (int i = 0; i < rows && off + i < n; i++) {
            Part *p = &part[off + i];
            int y = 20 + i * 12, dir = p->name[0] && p->name[strlen(p->name) - 1] == '/';
            char sz[40];
            if (p->sel) rect(2, y, W - 14, 12, HBG);
            textn(8, y + 2, p->name, (W - 110) / 8, p->sel ? HFG : dir ? RED : BLUE, CLEAR);
            if (!dir) text_right(W - 18, y + 2, size_text(p->size, sz), p->sel ? HFG : DGRAY);
            if (hit(2, y, W - 14, 12)) {
                int k = off + i;
                if (SHIFT(&e) && cur >= 0) for (int j = cur < k ? cur : k; j <= (cur < k ? k : cur); j++) part[j].sel = 1;
                else if (CTRL(&e)) p->sel = !p->sel;
                else { for (int j = 0; j < n; j++) part[j].sel = 0; p->sel = 1; }
                cur = k;
                if (dir) for (int j = 0; j < n; j++) if (!strncmp(part[j].name, p->name, strlen(p->name))) part[j].sel = p->sel;
            }
        }
        if (!n) text(10, 28, path[0] && note[0] ? note : "Open a ZIP, TAR, 7z, RAR or ISO file, or pack a folder.", DGRAY, CLEAR);
        vscroll(W - 10, 20, rows * 12, n, rows, &off);
        rect(0, H - 13, W, 13, BLUE);
        if (job.state == JOB_RUNNING) textf(6, H - 10, WHITE, "Working %.*s", (int)(z_ms() / 300 % 4), "...");
        else if (note[0]) text(6, H - 10, note, WHITE, CLEAR);
        else textf(6, H - 10, WHITE, ns ? "%d parts, %d chosen" : "%d parts", n, ns);
        z_present(v);
        const char *b = strrchr(path, '/');
        snprintf(t, sizeof t, "Seal  %.200s", b ? b + 1 : "");
        if (strcmp(t, was)) { z_title(v, t); strcpy(was, t); }
        if (e.type == EV_CLOSE || (e.type == EV_KEY && e.key == XK_Escape)) return 0;
        if (e.type == EV_KEY && CTRL(&e) && e.key == XK_a) for (int i = 0; i < n; i++) part[i].sel = 1;
        int busy = job.state != JOB_IDLE;
        if (act == 1 && !busy) { char p[1200]; snprintf(p, sizeof p, "%s", path[0] ? path : home_dir()); if (path[0]) *strrchr(p, '/') = 0; else strcat(p, "/Downloads"); if (ask_file("Open archive", p, sizeof p, 0, ARCHIVES)) { strcpy(path, p); load(); off = 0; } }
        if ((act == 2 && n) || (act == 3 && ns)) {
            if (!busy) {
                char base[300];
                snprintf(base, sizeof base, "%.250s", strrchr(path, '/') + 1);
                char *d = strchr(base + 1, '.');
                if (d) *d = 0;
                snprintf(to, sizeof to, "%.*s", (int)(strrchr(path, '/') - path), path);
                if (ask_file("Unpack into which folder?", to, sizeof to, 0, "/")) {
                    int tops = 0;                       /* many loose files get a folder of their own */
                    char first[300] = "";
                    for (int i = 0; i < n; i++) { char h[300]; snprintf(h, sizeof h, "%.*s", (int)strcspn(part[i].name, "/"), part[i].name); if (strcmp(h, first)) { strcpy(first, h); tops++; } }
                    if (tops > 1 && act == 2) { size_t l = strlen(to); snprintf(to + l, sizeof to - l, "/%s", base); for (int k = 2; !access(to, F_OK) && k < 100; k++) snprintf(to + l, sizeof to - l, "/%s %d", base, k); }
                    unpack(to, act == 3);
                }
            }
        }
        if (act == 4 && !busy) make_new();
        if (act || e.type == EV_DOWN || e.type == EV_KEY) { e.type = EV_TICK; continue; }
        ui = NULL;
        z_next(busy ? 200 : 1000, &e);
    }
}
