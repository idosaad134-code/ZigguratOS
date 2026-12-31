/* Tablet Market: get more apps and games. ZPM does the work. */
#include "z16.h"
#include <unistd.h>

typedef struct { char name[64], title[80], about[200], kind[24], icon[32], version[24], size[24], cmd[300]; int have, sel; } Good;
static Good *g;
static int n;
static Job jlist, job;

static void take(char *t) {
    n = 0;
    for (char *b = t; b && *b; ) {
        char *e = strstr(b, "\n\n");
        if (e) *e = 0;
        Good q = { "", "", "", "", "tablet", "", "", "", 0, 0 };
        char *ctx;
        for (char *l = strtok_r(b, "\n", &ctx); l; l = strtok_r(NULL, "\n", &ctx)) {
            char *c = strstr(l, ": ");
            if (!c) continue;
            *c = 0;
            c += 2;
            static const char *const k[] = { "name", "title", "about", "kind", "icon", "version", "size" };
            char *to[] = { q.name, q.title, q.about, q.kind, q.icon, q.version, q.size };
            int cap[] = { 64, 80, 200, 24, 32, 24, 24 };
            for (int i = 0; i < 7; i++) if (!strcmp(l, k[i])) snprintf(to[i], cap[i], "%s", c);
        }
        if (q.name[0] && q.title[0]) {
            char p[200];
            snprintf(p, sizeof p, "/var/lib/zpm/%s/pkg.txt", q.name);
            q.have = !access(p, F_OK);
            snprintf(p, sizeof p, "/usr/local/share/applications/zpm-%s.desktop", q.name);
            FILE *f = fopen(p, "r");
            char x[400];
            while (f && fgets(x, sizeof x, f)) if (!strncmp(x, "Exec=", 5)) { x[strcspn(x, "\n")] = 0; snprintf(q.cmd, sizeof q.cmd, "%s", x + 5); }
            if (f) fclose(f);
            if (n % 32 == 0) g = realloc(g, sizeof *g * (n + 32));
            g[n++] = q;
        }
        b = e ? e + 2 : NULL;
    }
}

int market_main(int argc, char **argv) {
    static const char *const kinds[][2] = { { "", "Everything" }, { "game", "Games" }, { "app", "Apps" }, { "tool", "Tools" }, { "big", "Big programs" }, { "+", "Installed" } };
    static const char *const load[] = { "sh", "-c", "[ -s /var/lib/zpm/index.txt ] && [ -z \"$(find /var/lib/zpm/index.txt -mmin +360)\" ] || zpm update >&2; cat /var/lib/zpm/index.txt", NULL };
    z_init();
    if (argc > 1 && argv[1][0] == '/') {                /* a .zpk file was opened */
        char m[500], o[2000];
        const char *b = strrchr(argv[1], '/') + 1;
        snprintf(m, sizeof m, "Install %.200s? Only do this with packages from people you trust.", b);
        if (ask("Tablet Market", "market", m, "Install", "Cancel", NULL) != 0) return 0;
        const char *a[] = { "zpm", "install", argv[1], NULL };
        run_wait(a, o, sizeof o);
        o[strcspn(o, "\n")] = 0;
        ask("Tablet Market", "market", o, "OK", NULL, NULL);
        return 0;
    }
    Win *v = z_app("market", "Tablet Market", "market", 500, 316, 0);
    Field f;
    int kind = 0, off = 0, sel = -1, typing = 0;
    char busy[100] = "", msg[300] = "", picked[64] = "";
    int msg_bad = 0;
    field_set(&f, "");
    job_start(&jlist, load);
    Ev e = { .type = EV_TICK };
    for (;;) {
        enum { SIDE = 112, RH = 31 };
        int W = v->w, H = v->h, y = 22, rows = (H - 38) / RH, act = 0, k = 0;
        if (jlist.state == JOB_DONE) { char *t = strdup(jlist.out), *s = strstr(t, "name: "); take(s ? s : t); free(t); jlist.state = JOB_IDLE; if (!n) { snprintf(msg, sizeof msg, "The Tablet Market can't be reached. Are you online?"); msg_bad = 1; } }
        if (job.state == JOB_DONE) {
            char *t = job.out, *last = t;
            for (char *p = t; *p; p++) if (*p == '\n' && p[1]) last = p + 1;
            last[strcspn(last, "\n")] = 0;
            snprintf(msg, sizeof msg, "%.280s", last);
            msg_bad = job.code != 0;
            play_sound(job.code ? "error" : "note");
            busy[0] = 0;
            job.state = JOB_IDLE;
            job_start(&jlist, load);
        }
        zg = v;
        ui = &e;
        if (e.type == EV_KEY) { if (e.key == XK_Escape && !f.s[0]) return 0; if (e.key == XK_Escape) field_set(&f, ""); if (field_key(&f, &e)) { off = 0; sel = -1; } }
        (void)typing;
        rect(0, 0, W, H, WHITE);
        rect(0, 0, W, 18, PIC(BROWN));
        for (int x = 0; x < W; x += 16) { rect(x, 0, 8, 5, PIC(LRED)); rect(x + 1, 5, 6, 1, PIC(LRED)); rect(x + 8, 0, 8, 5, PIC(WHITE)); rect(x + 9, 5, 6, 1, PIC(WHITE)); }
        text(8, 8, "Everything here is free.", PIC(YELLOW), CLEAR);
        field_draw(&f, W - 190, 3, 184, 1, 0);
        if (!f.s[0]) text(W - 182, 6, "Search", LGRAY, CLEAR);
        for (int i = 0; i < 6; i++) {
            int o = over(4, y, SIDE - 8, 14);
            if (o || i == kind) rect(4, y, SIDE - 8, 14, o ? HBG : LGRAY);
            text(9, y + 3, kinds[i][1], o ? HFG : BLUE, CLEAR);
            if (hit(4, y, SIDE - 8, 14)) { kind = i; off = 0; sel = -1; }
            y += 16;
        }
        icon_big(SIDE / 2 - 24, H - 74, "market", 3);
        rect(SIDE - 1, 18, 1, H - 31, BLUE);
        int list[500];
        for (int i = 0; i < n && k < 500; i++) {
            const char *w = kinds[kind][0];
            if (w[0] == '+' ? !g[i].have : (w[0] && strcmp(w, g[i].kind))) continue;
            if (f.s[0] && !strcasestr(g[i].title, f.s) && !strcasestr(g[i].about, f.s) && !strcasestr(g[i].name, f.s)) continue;
            list[k++] = i;
        }
        if (e.type == EV_WHEEL) off -= e.button;
        if (off > k - rows) off = k - rows;
        if (off < 0) off = 0;
        for (int i = 0; i < rows && off + i < k; i++) {
            Good *q = &g[list[off + i]];
            int x = SIDE + 2, yy = 20 + i * RH, w = W - SIDE - 14, s = off + i == sel;
            if (hit(x, yy, w, RH)) { sel = off + i; s = 1; }
            if (s) rect(x, yy, w, RH - 1, HBG);
            icon(x + 4, yy + 7, icon_rows(q->icon) ? q->icon : "tablet");
            textn(x + 26, yy + 4, q->title, 22, s ? HFG : RED, CLEAR);
            textn(x + 26, yy + 15, q->about, (w - 100) / 8, s ? HFG : BLUE, CLEAR);
            const char *b = q->have ? q->cmd[0] ? "Open" : "Remove" : "Get it";
            int bx = x + w - bwidth(b);
            int now = busy[0] && !strcmp(picked, q->name);
            if (now) text(bx - 16, yy + 10, z_ms() / 400 % 2 ? "Working" : "Working.", s ? HFG : PURPLE, CLEAR);
            else if (button(bx, yy + 8, b, WHITE, q->have ? q->cmd[0] ? BLUE : DGRAY : busy[0] ? LGRAY : GREEN)) { sel = off + i; act = q->have ? q->cmd[0] ? 2 : 3 : 1; }
            if (q->have && q->cmd[0] && hit2(x, yy, w, RH)) { static const Item m[] = { { .label = "Open" }, { .label = "Remove" }, { NULL } }; int c = popup_here(m); sel = off + i; act = c == 0 ? 2 : c == 1 ? 3 : 0; }
            text_right(x + w - bwidth(b) - 6 + 0 * now, yy + 4, q->have ? "" : q->size, s ? HFG : DGRAY);
            rect(x, yy + RH - 1, w, 1, LGRAY);
        }
        if (!n) text(SIDE + 12, 30, jlist.state == JOB_RUNNING ? "The caravan is on its way ..." : msg_bad ? msg : "", msg_bad ? RED : PURPLE, CLEAR);
        else if (!k) text(SIDE + 12, 30, kind == 5 ? "Nothing installed yet." : "Nothing with that name.", DGRAY, CLEAR);
        vscroll(W - 10, 19, rows * RH, k, rows, &off);
        rect(0, H - 13, W, 13, BLUE);
        if (busy[0]) textn(6, H - 10, busy, (W - 10) / 8, WHITE, CLEAR);
        else if (msg[0]) textn(6, H - 10, msg, (W - 10) / 8, msg_bad ? HBG : WHITE, CLEAR);
        else textf(6, H - 10, WHITE, "%d things. Right-click an app to remove it.", n);
        z_present(v);
        if (e.type == EV_CLOSE) { if (!busy[0] || ask("Tablet Market", "market", "It is still working. Leave anyway?", "Wait", "Leave", NULL) == 1) return 0; }
        if (act && sel >= 0 && sel < k) {
            Good *q = &g[list[sel]];
            if (act == 2) launch(q->cmd);
            else if (!busy[0]) {
                char m[300];
                snprintf(m, sizeof m, "Remove %s?", q->title);
                if (act == 3 && ask("Tablet Market", "market", m, "Remove", "Keep", NULL) != 0) { e.type = EV_TICK; continue; }
                snprintf(picked, sizeof picked, "%s", q->name);
                snprintf(busy, sizeof busy, act == 1 ? "Getting %.70s ..." : "Removing %.70s ...", q->title);
                const char *a[] = { "zpm", act == 1 ? "install" : "remove", q->name, NULL };
                job_start(&job, a);
                msg[0] = 0;
            }
        }
        if (act || e.type == EV_DOWN || e.type == EV_KEY) { e.type = EV_TICK; continue; }
        ui = NULL;
        z_next(busy[0] || jlist.state != JOB_IDLE ? 200 : 1000, &e);
    }
}
