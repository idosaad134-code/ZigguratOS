/* Sound: choose where sound comes out, and how loud. Uses PipeWire through pactl. */
#include "z16.h"

typedef struct { char id[200], name[200]; int vol, mute, sink; } Dev;
static Dev dev[48];
static int ndev;
static char def[2][200];
static Job jout, jin, jinfo, jset;
static int drag = -1, held, want = -1, sent = -1;     /* the slider being moved, and whether the button is still down */
static char drag_id[200];

static void parse(Job *j, int sink) {
    if (j->state != JOB_DONE) return;
    Dev list[24];
    int n = 0, monitor = 0;
    char *ctx;
    Dev d;
    memset(&d, 0, sizeof d);
    for (char *l = strtok_r(j->out, "\n", &ctx);; l = strtok_r(NULL, "\n", &ctx)) {
        if (!l || !strncmp(l, "Sink #", 6) || !strncmp(l, "Source #", 8)) {
            if (d.id[0] && !monitor && n < 24) list[n++] = d;
            memset(&d, 0, sizeof d);
            monitor = 0;
            if (!l) break;
            continue;
        }
        while (*l == ' ' || *l == '\t') l++;
        if (!strncmp(l, "Name: ", 6)) snprintf(d.id, sizeof d.id, "%s", l + 6);
        else if (!strncmp(l, "Description: ", 13)) snprintf(d.name, sizeof d.name, "%s", l + 13);
        else if (!strncmp(l, "Mute: ", 6)) d.mute = !strcmp(l + 6, "yes");
        else if (!strncmp(l, "Volume: ", 8)) { char *p = strchr(l, '/'); if (p) d.vol = atoi(p + 1); }
        else if (!sink && !strncmp(l, "Monitor of Sink: ", 17) && strcmp(l + 17, "n/a")) monitor = 1;
    }
    if (j->code == 0) {                     /* replace just this kind of device */
        int m = 0;
        Dev all[48];
        if (sink) { memcpy(all, list, sizeof(Dev) * n); m = n; for (int i = 0; i < ndev; i++) if (!dev[i].sink) all[m++] = dev[i]; }
        else { for (int i = 0; i < ndev; i++) if (dev[i].sink) all[m++] = dev[i]; memcpy(all + m, list, sizeof(Dev) * n); m += n; }
        if (sink) for (int i = 0; i < n; i++) all[i].sink = 1;
        ndev = m;
        memcpy(dev, all, sizeof(Dev) * m);
        if (drag >= 0)
            for (int i = 0; i < ndev; i++) if (!strcmp(dev[i].id, drag_id)) { drag = i; dev[i].vol = want; }
    }
    j->state = JOB_IDLE;
}

static void refresh(void) {
    const char *a[] = { "pactl", "list", "sinks", NULL }, *b[] = { "pactl", "list", "sources", NULL }, *c[] = { "pactl", "info", NULL };
    if (jout.state == JOB_IDLE) job_start(&jout, a);
    if (jin.state == JOB_IDLE) job_start(&jin, b);
    if (jinfo.state == JOB_IDLE) job_start(&jinfo, c);
}

int sound_main(int argc, char **argv) {
    (void)argc; (void)argv;
    z_init();
    enum { W = 376, H = 240, CELLS = 24 };
    Win *v = z_open("sound", "Sound", -1, -1, W, H, Z_FIXED);
    z_icon(v, "sound");
    XMapWindow(zd, v->id);
    refresh();
    long last = z_ms();
    int scroll = 0;
    Ev e = { .type = EV_TICK };
    for (;;) {
        parse(&jout, 1);
        parse(&jin, 0);
        if (jinfo.state == JOB_DONE) {
            char *p = strstr(jinfo.out, "Default Sink: "), *q = strstr(jinfo.out, "Default Source: ");
            if (p) sscanf(p + 14, "%199s", def[0]);
            if (q) sscanf(q + 16, "%199s", def[1]);
            jinfo.state = JOB_IDLE;
        }
        if (jset.state == JOB_DONE) { jset.state = JOB_IDLE; refresh(); }
        if (e.type == EV_WHEEL) scroll -= e.button * 16;
        int need = 30 + ndev * 30 + 40, lim = need - (H - 24);
        if (scroll > lim) scroll = lim;
        if (scroll < 0) scroll = 0;

        ui = &e;
        rect(0, 0, W, H, WHITE);
        int y = 8 - scroll;
        if (!ndev) text(8, 8, jout.state == JOB_RUNNING ? "Looking for speakers ..." : "No sound devices found.", LRED, CLEAR);
        for (int kind = 1; kind >= 0 && ndev; kind--) {
            text(8, y, kind ? "Sound comes out of:" : "Microphone:", DGRAY, CLEAR);
            y += 13;
            for (int i = 0; i < ndev; i++) {
                Dev *d = &dev[i];
                if (d->sink != kind) continue;
                int on = !strcmp(d->id, def[kind ? 0 : 1]), hot = over(4, y - 2, W - 8, 11);
                if (on) rect(4, y - 2, W - 8, 11, YELLOW);
                text(8, y, on ? "►" : " ", RED, CLEAR);
                textn(20, y, d->name, (W - 28) / 8, hot ? RED : on ? BLUE : DGRAY, CLEAR);
                if (hit(4, y - 2, W - 8, 11) && y < H - 24 && jset.state == JOB_IDLE) {
                    const char *a[] = { "pactl", kind ? "set-default-sink" : "set-default-source", d->id, NULL };
                    strcpy(def[kind ? 0 : 1], d->id);
                    job_start(&jset, a);
                }
                y += 12;
                int bx = 20, bw = CELLS * 8;
                if (hit(bx - 6, y - 2, bw + 12, 12) && y < H - 24) { drag = i; held = 1; strcpy(drag_id, d->id); sent = -1; }
                if (drag == i && held && (e.type == EV_DOWN || e.type == EV_MOVE)) {
                    int pct = (e.x - bx) * 100 / bw;
                    want = d->vol = pct < 0 ? 0 : pct > 100 ? 100 : pct;
                    d->mute = 0;
                }
                bar(bx, y, CELLS, d->vol, d->mute ? DGRAY : kind ? LPURPLE : CYAN, LGRAY);
                rect(bx + bw * (d->vol > 100 ? 100 : d->vol) / 100 - 1, y - 2, 3, 12, BLACK);
                char b[16];
                snprintf(b, sizeof b, "%3d%%", d->vol);
                text(bx + bw + 10, y, b, BLACK, CLEAR);
                if (button(bx + bw + 52, y - 3, d->mute ? "Muted" : "Mute", WHITE, d->mute ? RED : BLUE) && y < H - 24 && jset.state == JOB_IDLE) {
                    const char *a[] = { "pactl", kind ? "set-sink-mute" : "set-source-mute", d->id, "toggle", NULL };
                    d->mute = !d->mute;
                    job_start(&jset, a);
                }
                y += 18;
            }
            y += 4;
        }
        rect(0, H - 21, W, 21, WHITE);
        rect(0, H - 21, W, 1, BLUE);
        if (button(8, H - 17, "Play a test sound", WHITE, GREEN)) launch("paplay /usr/local/share/ziggurat/test.wav");
        text(W - 8 - 20 * 8, H - 14, "Click a name to use", DGRAY, CLEAR);
        ui = NULL;
        z_present(v);

        if (drag >= 0 && want >= 0 && want != sent && jset.state == JOB_IDLE) {
            char pct[16];
            snprintf(pct, sizeof pct, "%d%%", want);
            const char *a[] = { "sh", "-c", "pactl set-$1-mute \"$2\" 0; pactl set-$1-volume \"$2\" $3", "sh",
                                dev[drag].sink ? "sink" : "source", drag_id, pct, NULL };
            sent = want;
            job_start(&jset, a);
        }
        if (e.type == EV_UP) held = 0;
        if (drag >= 0 && !held && want == sent && jset.state == JOB_IDLE) drag = want = -1;
        if (e.type == EV_CLOSE || (e.type == EV_KEY && e.key == XK_Escape)) return 0;
        if (z_ms() - last > 1500) { refresh(); last = z_ms(); }
        int busy = jset.state != JOB_IDLE || jout.state != JOB_IDLE || jin.state != JOB_IDLE || drag >= 0;
        z_next(busy ? 50 : 400, &e);
    }
}
