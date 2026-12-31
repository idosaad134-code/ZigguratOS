/* Watchtower: what the PC is doing. Graphs, programs, logs, disks and hardware. */
#include "z16.h"
#include <ctype.h>
#include <dirent.h>
#include <pwd.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

enum { HIST = 300 };
static float hist[4][HIST];
static int nh;
static double net_in, net_out, dsk_r, dsk_w, mem_used, mem_all;
static int cores;
static float core[128];

static void sample(void) {
    static unsigned long long pt[129], pi[129], pn[2], pd[2];
    static long last;
    char l[512], nm[64];
    long now = z_ms();
    double dt = last ? (now - last) / 1000.0 : 1;
    int k = 0;
    FILE *f = fopen("/proc/stat", "r");
    while (f && fgets(l, sizeof l, f) && !strncmp(l, "cpu", 3) && k < 129) {
        unsigned long long v[8] = { 0 }, t = 0;
        sscanf(l, "%*s %llu %llu %llu %llu %llu %llu %llu %llu", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7);
        for (int i = 0; i < 8; i++) t += v[i];
        unsigned long long id = v[3] + v[4];
        double p = t > pt[k] ? 1 - (double)(id - pi[k]) / (t - pt[k]) : 0;
        if (k) core[k - 1] = p; else { memmove(hist[0], hist[0] + 1, sizeof(float) * (HIST - 1)); hist[0][HIST - 1] = last ? p : 0; }
        pt[k] = t;
        pi[k++] = id;
    }
    if (f) fclose(f);
    cores = k - 1;
    double av = 0, v;
    f = fopen("/proc/meminfo", "r");
    while (f && fscanf(f, "%63s %lf kB\n", nm, &v) == 2) { if (!strcmp(nm, "MemTotal:")) mem_all = v; if (!strcmp(nm, "MemAvailable:")) { av = v; break; } }
    if (f) fclose(f);
    mem_used = mem_all - av;
    unsigned long long in = 0, out = 0, r = 0, w = 0;
    f = fopen("/proc/net/dev", "r");
    while (f && fgets(l, sizeof l, f)) { unsigned long long a, b; char *c = strchr(l, ':'); if (!c) continue; *c = 0; char *n = l; while (*n == ' ') n++; if (!strcmp(n, "lo")) continue; if (sscanf(c + 1, "%llu %*u %*u %*u %*u %*u %*u %*u %llu", &a, &b) == 2) { in += a; out += b; } }
    if (f) fclose(f);
    f = fopen("/proc/diskstats", "r");
    while (f && fgets(l, sizeof l, f)) { unsigned long long a, b; char p[100]; if (sscanf(l, "%*d %*d %63s %*u %*u %llu %*u %*u %*u %llu", nm, &a, &b) != 3) continue; snprintf(p, sizeof p, "/sys/block/%s", nm); if (access(p, F_OK) || !strncmp(nm, "loop", 4) || !strncmp(nm, "ram", 3) || !strncmp(nm, "dm-", 3)) continue; r += a; w += b; }
    if (f) fclose(f);
    if (last) { net_in = (in - pn[0]) / dt; net_out = (out - pn[1]) / dt; dsk_r = (r - pd[0]) * 512 / dt; dsk_w = (w - pd[1]) * 512 / dt; }
    pn[0] = in; pn[1] = out; pd[0] = r; pd[1] = w;
    double q[4] = { 0, mem_all > 0 ? mem_used / mem_all : 0, net_in + net_out, dsk_r + dsk_w };
    for (int i = 1; i < 4; i++) { memmove(hist[i], hist[i] + 1, sizeof(float) * (HIST - 1)); hist[i][HIST - 1] = q[i]; }
    if (nh < HIST) nh++;
    last = now;
}

static void graph(int x, int y, int w, int h, int k, int c, const char *name, const char *val) {
    float top = 1;
    if (k > 1) { top = 20000; for (int i = 0; i < w - 2 && i < HIST; i++) if (hist[k][HIST - 1 - i] > top) top = hist[k][HIST - 1 - i]; }
    rect(x, y, w, h, PIC(BLACK));
    for (int i = 1; i < 4; i++) for (int j = 1; j < w - 1; j += 2) pset(x + j, y + h * i / 4, PIC(DGRAY));
    for (int i = 0; i < w - 2 && i < nh; i++) {
        int q = hist[k][HIST - 1 - i] / top * (h - 4) + .5;
        rect(x + w - 2 - i, y + h - 1 - q, 1, q, PIC(c));
        pset(x + w - 2 - i, y + h - 1 - q, PIC(WHITE));
    }
    frame(x, y, w, h, BLUE);
    int tight = (ulen(name) + 1 + ulen(val)) * 8 > w;       /* then the name goes into the picture */
    if (tight) text(x + 4, y + 4, name, PIC(LGRAY), CLEAR);
    else text(x, y + h + 3, name, BLUE, CLEAR);
    text_right(x + w, y + h + 3, val, RED);
}

typedef struct { int pid, uid; char name[64]; double cpu, mem; unsigned long long t; } Proc;
static Proc *pr, *old;
static int np, no, by, everyone;
static int cmp(const void *a, const void *b) { const Proc *x = a, *y = b; if (by == 1 && x->mem != y->mem) return x->mem < y->mem ? 1 : -1; if (by == 0 && x->cpu != y->cpu) return x->cpu < y->cpu ? 1 : -1; int c = strcasecmp(x->name, y->name); return c ? c : x->pid - y->pid; }
static void processes(void) {
    static long last;
    long now = z_ms();
    double dt = last ? (now - last) / 1000.0 : 1, hz = sysconf(_SC_CLK_TCK), pg = sysconf(_SC_PAGESIZE);
    if (!pr) { pr = malloc(sizeof *pr * 4000); old = malloc(sizeof *old * 4000); }
    Proc *t = old; old = pr; pr = t; no = np; np = 0;
    DIR *d = opendir("/proc");
    struct dirent *e;
    while (d && (e = readdir(d)) && np < 4000) {
        if (!isdigit((unsigned char)e->d_name[0])) continue;
        char p[300], l[1024], cl[300] = "";
        struct stat st;
        snprintf(p, sizeof p, "/proc/%s", e->d_name);
        if (stat(p, &st) || (!everyone && st.st_uid != getuid())) continue;
        snprintf(p, sizeof p, "/proc/%s/stat", e->d_name);
        FILE *f = fopen(p, "r");
        if (!f) continue;
        int ok = fgets(l, sizeof l, f) != NULL;
        fclose(f);
        char *a = strchr(l, '('), *b = strrchr(l, ')');
        unsigned long long ut = 0, sy = 0;
        long rss = 0;
        if (!ok || !a || !b || sscanf(b + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu %*d %*d %*d %*d %*d %*d %*u %*u %ld", &ut, &sy, &rss) != 3) continue;
        Proc *q = &pr[np++];
        q->pid = atoi(e->d_name);
        q->uid = st.st_uid;
        snprintf(q->name, sizeof q->name, "%.*s", (int)(b - a - 1), a + 1);
        if (!strcmp(q->name, "zigui") || !strcmp(q->name, "zs")) {         /* say which of our parts it is */
            snprintf(p, sizeof p, "/proc/%s/cmdline", e->d_name);
            f = fopen(p, "r");
            if (f) { size_t k = fread(cl, 1, sizeof cl - 1, f); fclose(f); for (size_t i = 0; i + 1 < k; i++) if (!cl[i]) cl[i] = ' '; }
            char *s = strchr(cl, ' ');
            if (s) { s++; for (int i = 0; i < nzapps; i++) { const char *c = strchr(zapps[i].cmd, ' '); if (c && !strncmp(c + 1, s, strlen(c + 1)) && !strncmp(zapps[i].cmd, "zigui", 5)) { snprintf(q->name, sizeof q->name, "%s", zapps[i].name); s = NULL; break; } } if (s) snprintf(q->name, sizeof q->name, "%.50s", cl); }
        }
        q->t = ut + sy;
        q->mem = rss * pg;
        q->cpu = 0;
        for (int i = 0; i < no; i++) if (old[i].pid == q->pid) { q->cpu = (q->t - old[i].t) / hz / dt * 100; break; }
    }
    if (d) closedir(d);
    last = now;
    qsort(pr, np, sizeof *pr, cmp);
}

static void log_paint(const char *s, int n, uint8_t *c, int *st) {
    (void)st;
    int k = strcasestr(s, "error") || strcasestr(s, "fail") || strcasestr(s, "crash") ? RED : strcasestr(s, "warn") ? BROWN : BLUE;
    memset(c, k, n);
    for (int i = 0; i < 15 && i < n; i++) c[i] = DGRAY;
}

int watch_main(int argc, char **argv) {
    static const char *const names[] = { "Overview", "Programs", "Logs", "Disks", "Hardware", NULL };
    static const char *const logs[][2] = { { "System", "sudo -n journalctl -b --no-pager -n 3000 -o short 2>&1" }, { "Errors", "sudo -n journalctl -b -p warning --no-pager -n 2000 -o short 2>&1" }, { "Linux", "sudo -n dmesg -T --color=never 2>&1 | tail -3000" },
        { "Desktop", "tail -2000 ~/.local/share/ziggurat/desktop.log" }, { "Crashes", "cat /var/log/ziggurat-crashes 2>/dev/null || echo 'Nothing has crashed.'" }, { "Messages", "tail -500 ~/.local/share/ziggurat/messages 2>/dev/null || echo 'No messages yet.'" } };
    int tab = argc > 1 ? atoi(argv[1]) : 0, was = -1, sel_pid = 0, off = 0, src = 0, find_on = 0;
    Win *v = z_app("watch", "Watchtower", "watchtower", 480, 300, 0);
    static Job jl, jd, jh;
    static Doc doc;
    Field find;
    field_set(&find, "");
    doc_new(&doc);
    doc.readonly = 1;
    doc.paint = log_paint;
    sample();
    long next = z_ms() + 400;
    Ev e = { .type = EV_TICK };
    for (;;) {
        int W = v->w, H = v->h, again = 0;
        char b[300], s1[40], s2[40];
        if (z_ms() >= next) { sample(); if (tab == 1) processes(); next = z_ms() + 1000; }
        zg = v;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        tab = tabs(6, 4, names, tab);
        rect(0, 18, W, 1, BLUE);
        if (tab != was) { off = 0; was = tab; if (tab == 1) { processes(); next = z_ms() + 500; } if (tab == 2) { const char *a[] = { "sh", "-c", logs[src][1], NULL }; job_start(&jl, a); }
            if (tab == 3) { const char *a[] = { "bash", "-c", "lsblk -dbnP -o NAME,SIZE,RO,TRAN,MODEL,TYPE | grep -v 'TYPE=\"loop\"' | grep 'TYPE=\"disk\"' | grep -v 'NAME=\"zram' | while read -r l; do echo \"D $l\"; eval \"$(sed 's/MODEL=\"[^\"]*\"//' <<< \"$l\")\"; timeout 10 sudo -n smartctl -H -A \"/dev/$NAME\" 2>/dev/null | sed -n 's/^/S /p'; done; echo; df -B1 --output=source,size,used,target -x tmpfs -x devtmpfs -x squashfs -x overlay -x efivarfs 2>/dev/null | tail -n +2 | sed 's/^/F /'", NULL }; job_start(&jd, a); }
            if (tab == 4) { const char *a[] = { "/usr/local/lib/ziggurat/hardware", NULL }; job_start(&jh, a); } }
        if (tab == 0) {
            int gw = (W - 30) / 2, gh = (H - 104) / 2;
            snprintf(b, sizeof b, "%d%%", (int)(hist[0][HIST - 1] * 100 + .5));
            graph(10, 26, gw, gh, 0, GREEN, "Processor", b);
            snprintf(b, sizeof b, "%s of %s", size_text(mem_used * 1024, s1), size_text(mem_all * 1024, s2));
            graph(20 + gw, 26, gw, gh, 1, PURPLE, "Memory", b);
            snprintf(b, sizeof b, "▼%s/s ▲%s/s", size_text(net_in, s1), size_text(net_out, s2));
            graph(10, 44 + gh, gw, gh, 2, CYAN, "Internet", b);
            snprintf(b, sizeof b, "R %s/s  W %s/s", size_text(dsk_r, s1), size_text(dsk_w, s2));
            graph(20 + gw, 44 + gh, gw, gh, 3, LRED, "Disk", b);
            int y = 60 + 2 * gh;
            for (int i = 0; i < cores; i++) { int x = 10 + i * (W - 20) / cores, w = (W - 20) / cores - 1, q = core[i] * 12 + .5; if (w < 1) w = 1; rect(x, y + 2, w, 12, LGRAY); rect(x, y + 14 - q, w, q, core[i] > .85 ? RED : GREEN); }
            double up = 0;
            FILE *f = fopen("/proc/uptime", "r");
            if (f) { if (fscanf(f, "%lf", &up)) {} fclose(f); }
            static long tt; static int temp;
            if (z_ms() > tt) { char o[40]; sh_out(o, sizeof o, "for h in /sys/class/hwmon/hwmon*; do case $(cat $h/name) in k10temp|coretemp|zenpower|cpu_thermal|acpitz) cat $h/temp1_input;; esac; done 2>/dev/null | sort -n | tail -1"); temp = atoi(o) / 1000; tt = z_ms() + 4000; }
            int m = up / 60;
            snprintf(b, sizeof b, "Running for %d h %d min", m / 60, m % 60);
            if (temp) snprintf(b + strlen(b), sizeof b - strlen(b), "   %d°C", temp);
            text(10, H - 14, b, DGRAY, CLEAR);
            text_right(W - 10, H - 14, temp > 90 ? "It's hot in here." : hist[0][HIST - 1] > .9 ? "Working hard." : mem_used > mem_all * .9 ? "Memory is almost full." : "All is quiet.", PURPLE);
        } else if (tab == 1) {
            static const char *const head[] = { "Processor", "Memory", "Name" };
            int cx[3] = { W - 190, W - 96, 10 }, rows = (H - 56) / 11, sel = -1;
            for (int i = 0; i < 3; i++) { int hw = ulen(head[i]) * 8; if (hit(cx[i], 22, hw + 8, 11)) { by = i; qsort(pr, np, sizeof *pr, cmp); } text(cx[i], 24, head[i], over(cx[i], 22, hw + 8, 11) || by == i ? RED : DGRAY, CLEAR); }
            if (e.type == EV_WHEEL) off -= e.button * 3;
            for (int i = 0; i < np; i++) if (pr[i].pid == sel_pid) sel = i;
            if (e.type == EV_KEY && (e.key == XK_Down || e.key == XK_Up) && np) { sel += e.key == XK_Down ? 1 : -1; sel = sel < 0 ? 0 : sel >= np ? np - 1 : sel; sel_pid = pr[sel].pid; if (sel < off) off = sel; if (sel >= off + rows) off = sel - rows + 1; }
            if (off > np - rows) off = np - rows;
            if (off < 0) off = 0;
            for (int i = 0; i < rows && off + i < np; i++) {
                Proc *p = &pr[off + i];
                int y = 35 + i * 11, s = p->pid == sel_pid;
                if (s) rect(4, y, W - 16, 11, HBG);
                textn(10, y + 2, p->name, (W - 210) / 8, s ? HFG : p->uid == (int)getuid() ? BLUE : DGRAY, CLEAR);
                snprintf(b, sizeof b, "%.1f%%", p->cpu);
                text_right(W - 118, y + 2, b, s ? HFG : p->cpu > 50 ? RED : BLUE);
                text_right(W - 18, y + 2, size_text(p->mem, s1), s ? HFG : BLUE);
                if (hit(4, y, W - 16, 11)) sel_pid = p->pid;
            }
            vscroll(W - 10, 35, rows * 11, np, rows, &off);
            int x = 6;
            if ((tool(&x, H - 17, "End it", sel >= 0 ? RED : LGRAY) || (e.type == EV_KEY && e.key == XK_Delete)) && sel >= 0) {
                snprintf(b, sizeof b, "End %s? What isn't saved in it is lost.", pr[sel].name);
                int k = ask("Watchtower", "watchtower", b, "End it", "Force it", "Keep it"), pid = sel_pid;
                if (k == 0 || k == 1) { int sg = k ? SIGKILL : SIGTERM; if (kill(pid, sg)) { char o[100]; sh_out(o, sizeof o, "sudo -n kill -%d %d", sg, pid); } next = z_ms() + 300; }
                again = 1;
            }
            if (check(x + 8, H - 14, "Everything, also the system's", everyone)) { everyone = !everyone; processes(); }
            snprintf(b, sizeof b, "%d", np);
            text_right(W - 8, H - 14, b, DGRAY);
        } else if (tab == 2) {
            int x = 6;
            if (jl.state == JOB_DONE) { char *t = jl.out, *o = t; for (; *t; t++) if ((unsigned char)*t >= 32 || *t == '\n') *o++ = *t; *o = 0; doc_set(&doc, jl.out); doc.numbers = 0; doc_goto(&doc, doc.n - 1, 0); jl.state = JOB_IDLE; }
            for (int i = 0; i < 6; i++) if (tool(&x, 22, logs[i][0], i == src ? RED : BLUE)) { src = i; const char *a[] = { "sh", "-c", logs[src][1], NULL }; job_start(&jl, a); }
            if (e.type == EV_DOWN) find_on = over(x + 6, 22, W - x - 12, 14);
            if (e.type == EV_KEY && find_on) { if (field_key(&find, &e) || e.key == XK_Return) doc_find(&doc, find.s, 0); }
            else if (e.type == EV_KEY || e.type == EV_WHEEL || e.type == EV_DOWN || e.type == EV_UP || e.type == EV_MOVE) doc_event(&doc, &e, 4, 40, W - 6, H - 58);
            field_draw(&find, x + 6, 22, W - x - 12, find_on, 0);
            if (!find_on && !find.s[0]) text(x + 12, 25, "Find", LGRAY, CLEAR);
            doc.wrap = 1;
            doc_draw(&doc, 4, 40, W - 6, H - 58, 0);
            if (jl.state == JOB_RUNNING) text(10, 46, "Reading ...", PURPLE, CLEAR);
            x = 6;
            if (tool(&x, H - 16, "Read again", GREEN)) { const char *a[] = { "sh", "-c", logs[src][1], NULL }; job_start(&jl, a); }
            if (tool(&x, H - 16, "Save as a file", PURPLE)) { char p[600]; snprintf(p, sizeof p, "%s/Documents/log-%s.txt", home_dir(), logs[src][0]); int ok = doc_save(&doc, p); ask("Log", "watchtower", ok ? "Saved in Documents." : "Could not save it.", "OK", NULL, NULL); again = 1; }
            if (tool(&x, H - 16, "Report for help", DGRAY)) { launch("report; zigui say Report 'Report.txt is in your Home folder.' enki"); }
        } else if (tab == 3) {
            int y = 24 - off;
            if (e.type == EV_WHEEL) off -= e.button * 20;
            if (off < 0) off = 0;
            if (jd.state == JOB_RUNNING) text(10, 28, "Asking the disks how they feel ...", PURPLE, CLEAR);
            else if (jd.state == JOB_DONE) {
                char *cp = strdup(jd.out), *ctx, name[40] = "", health[60] = "", me[40] = "";
                int hot = 0, hours = 0, used = -1, y0 = 0;
                FILE *f = fopen("/run/ziggurat/disk", "r");
                if (f) { if (fscanf(f, "%39s", me)) {} fclose(f); }
                for (char *l = strtok_r(cp, "\n", &ctx); ; l = strtok_r(NULL, "\n", &ctx)) {
                    if (!l || l[0] == 'D' || l[0] == 'F') {
                        if (name[0]) {          /* finish the disk before this line */
                            int dy = 0;
                            char q[200] = "";
                            if (hours) snprintf(q + strlen(q), sizeof q - strlen(q), "%d hours used  ", hours);
                            if (hot) snprintf(q + strlen(q), sizeof q - strlen(q), "%d°C  ", hot);
                            if (used >= 0) snprintf(q + strlen(q), sizeof q - strlen(q), "%d%% worn", used);
                            text(38, y0 + 23, health[0] ? health : "No health report", strstr(health, "FAIL") ? RED : health[0] ? GREEN : DGRAY, CLEAR);
                            text(38 + 160, y0 + 23, q, DGRAY, CLEAR);
                            (void)dy;
                            name[0] = 0;
                        }
                        if (!l || l[0] == 'F') break;
                    }
                    if (l[0] == 'D') {
                        char m[80] = "", tr[20] = "";
                        long long sz = 0;
                        int ro = 0;
                        char *p;
                        if ((p = strstr(l, "NAME=\""))) sscanf(p + 6, "%39[^\"]", name);
                        if ((p = strstr(l, "SIZE=\""))) sz = atoll(p + 6);
                        if ((p = strstr(l, "RO=\""))) ro = atoi(p + 4);
                        if ((p = strstr(l, "TRAN=\""))) sscanf(p + 6, "%19[^\"]", tr);
                        if ((p = strstr(l, "MODEL=\""))) sscanf(p + 7, "%79[^\"]", m);
                        health[0] = 0; hot = hours = 0; used = -1;
                        y0 = y;
                        icon(12, y + 6, !strcmp(tr, "usb") ? "usb" : "tablet");
                        textn(38, y + 2, m[0] ? m : name, 26, BLUE, CLEAR);
                        text_right(W - 14, y + 2, size_text(sz, s1), BLUE);
                        text(38, y + 12, !strcmp(name, me) ? "ZigguratOS runs from this one." : ro ? "Locked: ZigguratOS only reads from it." : "Can be written.", !strcmp(name, me) ? PURPLE : DGRAY, CLEAR);
                        y += 40;
                    } else if (l[0] == 'S') {
                        char *c = strrchr(l, ' ');
                        if (strstr(l, "overall-health") || strstr(l, "SMART Health Status")) snprintf(health, sizeof health, strstr(l, "PASSED") || strstr(l, "OK") ? "Healthy" : "FAILING: save your files!");
                        if (strstr(l, "Temperature_Celsius") && !hot) { char *t = strstr(l, " - "); if (t) hot = atoi(t + 3); }
                        if (!strncmp(l, "S Temperature:", 14)) hot = atoi(l + 14);
                        if (strstr(l, "Power_On_Hours")) { char *t = strstr(l, " - "); if (t) hours = atoi(t + 3); }
                        if (!strncmp(l, "S Power On Hours:", 17)) { char *t = l + 17; hours = 0; while (*t) { if (isdigit((unsigned char)*t)) hours = hours * 10 + *t - '0'; t++; } }
                        if (!strncmp(l, "S Percentage Used:", 18)) used = atoi(l + 18);
                        (void)c;
                    }
                }
                free(cp);
                y += 4;
                text(12, y, "Space", RED, CLEAR);
                y += 13;
                struct statvfs fs;
                char p2[2][300];
                snprintf(p2[0], 300, "%s", home_dir());
                for (int i = 0; i < 1; i++) if (!statvfs(p2[i], &fs)) {
                    double all = (double)fs.f_blocks * fs.f_frsize, fr = (double)fs.f_bavail * fs.f_frsize;
                    text(12, y, access("/run/ziggurat/nosave", F_OK) ? "Your files on the stick" : "In memory only", BLUE, CLEAR);
                    snprintf(b, sizeof b, "%s of %s free", size_text(fr, s1), size_text(all, s2));
                    text_right(W - 14, y, b, DGRAY);
                    bar(12, y + 10, (W - 26) / 8, all > 0 ? 100 - fr * 100 / all : 0, fr < all * .1 ? RED : PURPLE, LGRAY);
                    y += 24;
                }
                char u[400];
                snprintf(u, sizeof u, "%s/USB", home_dir());
                DIR *d = opendir(u);
                struct dirent *de;
                while (d && (de = readdir(d))) {
                    if (de->d_name[0] == '.') continue;
                    snprintf(b, sizeof b, "%.200s/%.80s", u, de->d_name);
                    if (statvfs(b, &fs)) continue;
                    double all = (double)fs.f_blocks * fs.f_frsize, fr = (double)fs.f_bavail * fs.f_frsize;
                    textf(12, y, BLUE, "USB: %s", de->d_name);
                    snprintf(b, sizeof b, "%s of %s free", size_text(fr, s1), size_text(all, s2));
                    text_right(W - 14, y, b, DGRAY);
                    bar(12, y + 10, (W - 26) / 8, all > 0 ? 100 - fr * 100 / all : 0, PURPLE, LGRAY);
                    y += 24;
                }
                if (d) closedir(d);
                int over_ = y + off - H + 6;
                if (off > (over_ > 0 ? over_ : 0)) { off = over_ > 0 ? over_ : 0; again = e.type == EV_WHEEL; }
            }
            rect(0, 0, W, 18, WHITE);
            tabs(6, 4, names, tab);
            rect(0, 18, W, 1, BLUE);
        } else {
            static const char *const kinds[][3] = { { "pc", "PC", "enki" }, { "cpu", "Processor", "control" }, { "memory", "Memory", "tablet" }, { "graphics", "Graphics", "screen" }, { "screen", "Screen", "screen" }, { "sound", "Sound", "sound" }, { "wifi", "WiFi", "wifi" },
                { "cable", "Network", "web" }, { "bluetooth", "Bluetooth", "caravan" }, { "camera", "Camera", "seer" }, { "battery", "Battery", "power" }, { "disk", "Disk", "tablet" }, { "start", "Starts with", "restart" }, { "heat", "Heat", "fire" } };
            if (e.type == EV_WHEEL) off -= e.button * 20;
            if (off < 0) off = 0;
            int y = 24 - off;
            if (jh.state == JOB_RUNNING) text(10, 28, "Looking at every part ...", PURPLE, CLEAR);
            else if (jh.state == JOB_DONE) {
                char *cp = strdup(jh.out), *ctx;
                for (char *l = strtok_r(cp, "\n", &ctx); l; l = strtok_r(NULL, "\n", &ctx)) {
                    char *f[4] = { l, "", "", "" };
                    for (int i = 1; i < 4; i++) { char *c = strchr(f[i - 1], '|'); if (!c) break; *c = 0; f[i] = c + 1; }
                    int k = 0;
                    while (k < 14 && strcmp(kinds[k][0], f[0])) k++;
                    if (k == 14) continue;
                    int bad = !strcmp(f[3], "bad"), none = !strcmp(f[3], "none");
                    icon(8, y + 1, kinds[k][2]);
                    text(30, y + 1, kinds[k][1], RED, CLEAR);
                    text_right(W - 16, y + 1, bad ? "needs help" : none ? "" : !strcmp(f[3], "off") ? "idle" : "works", bad ? RED : GREEN);
                    textn(30, y + 11, f[1], (W - 50) / 8, none ? DGRAY : BLUE, CLEAR);
                    int more = f[2][0] != 0;
                    if (more) textn(30, y + 21, f[2], (W - 50) / 8, DGRAY, CLEAR);
                    y += more ? 34 : 24;
                }
                free(cp);
                int over_ = y + off - H + 6;
                if (off > (over_ > 0 ? over_ : 0)) { off = over_ > 0 ? over_ : 0; again = e.type == EV_WHEEL; }
            }
            rect(0, 0, W, 18, WHITE);
            tabs(6, 4, names, tab);
            rect(0, 18, W, 1, BLUE);
        }
        z_present(v);
        if (e.type == EV_CLOSE || (e.type == EV_KEY && e.key == XK_Escape)) return 0;
        if (again || tab != was || e.type == EV_DOWN || e.type == EV_KEY) { e.type = EV_TICK; continue; }
        ui = NULL;
        long left = next - z_ms();
        int busy = jl.state == JOB_RUNNING || jd.state == JOB_RUNNING || jh.state == JOB_RUNNING || jl.state == JOB_DONE;
        z_next(busy ? 60 : left < 10 ? 10 : left, &e);
    }
}
