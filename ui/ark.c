/* Ark: the window for backups (the script "ark" does the work). Also "zigui ram", the short memory test. */
#include "z16.h"
#include <dirent.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

int ram_main(int argc, char **argv) {           /* writes patterns into free memory and reads them back */
    long avail = 0;
    char k[64];
    long v;
    FILE *f = fopen("/proc/meminfo", "r");
    while (f && fscanf(f, "%63s %ld kB\n", k, &v) == 2) if (!strcmp(k, "MemAvailable:")) avail = v / 1024;
    if (f) fclose(f);
    long mb = argc > 1 ? atol(argv[1]) : avail / 2 > 6000 ? 6000 : avail / 2, bad = 0;
    size_t n = (size_t)mb << 17;                /* 8-byte words */
    volatile uint64_t *m = mmap(NULL, n * 8, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (m == MAP_FAILED || mb < 1) { puts("could not be tested"); return 0; }
    static const uint64_t pat[] = { 0x5555555555555555ULL, 0xAAAAAAAAAAAAAAAAULL, 0 };
    for (int p = 0; p < 3 && !bad; p++) {
        for (size_t i = 0; i < n; i++) m[i] = p == 2 ? i * 0x9E3779B97F4A7C15ULL : pat[p];
        for (size_t i = 0; i < n; i++) if (m[i] != (p == 2 ? i * 0x9E3779B97F4A7C15ULL : pat[p])) bad++;
    }
    if (bad) { printf("%ld faults in %ld MB. Don't trust this PC with important files.\n", bad, mb); return 1; }
    printf("%.1f GB tried, no faults\n", mb / 1024.0);
    return 0;
}

static void progress(int *pct, char *msg, int cap) {
    char p[300], l[300] = "";
    const char *r = getenv("XDG_RUNTIME_DIR");
    snprintf(p, sizeof p, "%s/ark-progress", r ? r : "/tmp");
    FILE *f = fopen(p, "r");
    if (f) { if (fgets(l, sizeof l, f)) { char *s = strchr(l, ' '); *pct = atoi(l); if (*pct > 100) *pct = 100; if (s) { s[strcspn(s, "\n")] = 0; snprintf(msg, cap, "%s", s + 1); } } fclose(f); }
}

int ark_main(int argc, char **argv) {
    (void)argc; (void)argv;
    enum { W = 380, H = 236 };
    static Job job;
    char to[1200] = "", msg[300] = "", found[6][400];
    int all = 1, doing = 0, pct = 0, nf = 0, ok = 0, bob = 0;
    Win *v = z_app("ark", "Ark", "ark", W, H, Z_FIXED);
    long look = 0;
    Ev e = { .type = EV_TICK };
    for (;;) {
        int again = 0;
        if (z_ms() > look && !doing) {          /* which sticks are there, and what do they carry? */
            char u[700], p[1100];
            snprintf(u, sizeof u, "%s/USB", home_dir());
            struct dirent **d;
            int n = scandir(u, &d, NULL, alphasort);
            nf = 0;
            for (int i = 0; i < n; i++) {
                if (d[i]->d_name[0] != '.' && nf < 6) {
                    snprintf(p, sizeof p, "%s/%s", u, d[i]->d_name);
                    if (!to[0]) snprintf(to, sizeof to, "%s", p);
                    struct dirent **q;
                    int m = scandir(p, &q, NULL, alphasort);
                    for (int j = m - 1; j >= 0; j--) { if (!strncmp(q[j]->d_name, "Ark-", 4) && strstr(q[j]->d_name, ".tar.zst") && !strstr(q[j]->d_name, ".part") && nf < 6) snprintf(found[nf++], 400, "%.140s/%.200s", p, q[j]->d_name); free(q[j]); }
                    if (m >= 0) free(q);
                }
                free(d[i]);
            }
            if (n >= 0) free(d);
            if (to[0] && access(to, F_OK)) to[0] = 0;
            look = z_ms() + 2000;
        }
        if (doing) progress(&pct, msg, sizeof msg);
        if (job.state == JOB_DONE) {
            progress(&pct, msg, sizeof msg);
            ok = job.code == 0;
            play_sound(ok ? "note" : "error");
            char mark[1300];
            snprintf(mark, sizeof mark, "%s/.ziggurat-ark", to);
            if (doing == 1 && ok && strstr(to, "/USB/") && access(mark, F_OK) && ask("Ark", "ark", "Make a new copy by itself every time you plug in this stick? The newest three are kept.", "Yes", "No", NULL) == 0) { FILE *f = fopen(mark, "w"); if (f) fclose(f); }
            doing = 0;
            look = 0;
            job.state = JOB_IDLE;
        }
        zg = v;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        for (int y = 0; y < 62; y++) for (int x = 0; x < W; x++) pset(x, y, PIC(y > 44 + ((x + bob) / 8 % 2) ? dither(x + bob, y, LBLUE, BLUE, .3 + (y - 44) / 30.0) : dither(x, y, LCYAN, WHITE, y / 60.0)));
        bob++;
        icon_big(20 + (doing ? pct * (W - 110) / 100 : 0), 2 + (bob / 4 % 2), "ark", 3);
        if (!doing) { bigtext(84, 10, "Ark", PIC(BLUE), 2); text(84, 30, "Keeps your files safe from floods.", PIC(BLUE), CLEAR); }
        text(12, 72, "Make a copy", RED, CLEAR);
        text(12, 86, "On:", DGRAY, CLEAR);
        const char *h = to[0] ? strstr(to, "/USB/") ? strstr(to, "/USB/") + 1 : to : "Plug in a USB stick";
        textn(44, 86, h, 30, to[0] ? BLUE : DGRAY, CLEAR);
        if (button(W - 12 - bwidth("Pick"), 83, "Pick", WHITE, BLUE) && !doing) { char p[1200]; snprintf(p, sizeof p, "%s", to[0] ? to : home_dir()); if (ask_file("Where to?", p, sizeof p, 0, "/")) strcpy(to, p); again = 1; }
        if (check(44, 101, "Everything, with settings and Firefox", all)) all = 1;
        if (check(44, 114, "Only my files", !all)) all = 0;
        if (button(12, 130, doing == 1 ? "Working ..." : "Make a copy now", WHITE, doing || !to[0] ? LGRAY : GREEN) && !doing && to[0]) {
            const char *a[] = { "ark", "backup", to, all ? "all" : "files", NULL };
            job_start(&job, a);
            doing = 1;
            pct = 0;
        }
        rect(0, 149, W, 1, BLUE);
        text(12, 156, "Copies that were found: click to put back", RED, CLEAR);
        for (int i = 0; i < nf && i < 4; i++) {
            const char *b = strrchr(found[i], '/') + 1;
            int y = 168 + i * 12, o = over(12, y, W - 24, 12);
            struct stat st;
            char sz[40] = "";
            if (!stat(found[i], &st)) size_text(st.st_size, sz);
            if (o) rect(12, y, W - 24, 12, HBG);
            textf(18, y + 2, o ? HFG : BLUE, "%.10s  %.2s:%.2s", b + 4, b + 15, b + 17);
            text_right(W - 18, y + 2, sz, o ? HFG : DGRAY);
            if (hit(12, y, W - 24, 12) && !doing) {
                int k = ask("Ark", "ark", "Put everything back where it was? Files that changed since then get their old content back.", "Put it back", "Into a new folder", "Cancel");
                char p[1400];
                snprintf(p, sizeof p, "%s/%.80s", home_dir(), "From the ark");
                const char *a[] = { "ark", "restore", found[i], k == 1 ? p : NULL, NULL };
                if (k == 0 || k == 1) { job_start(&job, a); doing = 2; pct = 0; }
                again = 1;
            }
        }
        if (!nf) text(18, 170, "None yet.", DGRAY, CLEAR);
        if (doing) { rect(12, H - 12, W - 24, 6, LGRAY); rect(12, H - 12, (W - 24) * pct / 100, 6, PURPLE); textn(100, 134, msg, 33, PURPLE, CLEAR); }
        else if (msg[0]) textn(12, H - 11, msg, 44, ok ? GREEN : RED, CLEAR);
        z_present(v);
        if (e.type == EV_CLOSE || (e.type == EV_KEY && e.key == XK_Escape)) { if (!doing || ask("Ark", "ark", "The ark is still being loaded. Leave anyway?", "Wait", "Leave", NULL) == 1) return 0; }
        if (again || e.type == EV_DOWN) { e.type = EV_TICK; continue; }
        z_next(doing ? 120 : 200, &e);
    }
}
