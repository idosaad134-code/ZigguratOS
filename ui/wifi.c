/* WiFi: pick a network, type the password, done. Uses NetworkManager. */
#include "z16.h"

typedef struct { char ssid[132], sec[48]; int sig, used, saved; } Net;
static Net nets[120];
static int nnets, sel, off;
static char saved[120][132];
static int nsaved;
static Job jlist, jsaved, jdev, jact;
static int radio = 1, have_card = 1, wired;
static char joined[132], msg[200];
static int msgcol = BLUE;

enum { LIST, ASK };
static int mode;
static char pass[70], target[132];
static int show_pass;

/* Splits one line of nmcli -t output; it writes ':' inside names as '\:'. */
static int split(char *l, char **f, int max) {
    int n = 0;
    char *o = l;
    f[n++] = l;
    for (char *p = l; *p; p++) {
        if (*p == '\\' && p[1]) { *o++ = *++p; continue; }
        if (*p == ':' && n < max) { *o++ = 0; f[n++] = o; continue; }
        *o++ = *p;
    }
    *o = 0;
    return n;
}

static int by_signal(const void *a, const void *b) {
    const Net *x = a, *y = b;
    return x->used != y->used ? y->used - x->used : y->sig - x->sig;
}

static void take_lists(void) {
    char *f[4], *l, *ctx;
    if (jsaved.state == JOB_DONE) {
        nsaved = 0;
        for (l = strtok_r(jsaved.out, "\n", &ctx); l && nsaved < 120; l = strtok_r(NULL, "\n", &ctx))
            if (split(l, f, 2) == 2 && strstr(f[0], "wireless")) snprintf(saved[nsaved++], 132, "%s", f[1]);
        jsaved.state = JOB_IDLE;
    }
    if (jdev.state == JOB_DONE) {
        have_card = wired = 0;
        for (l = strtok_r(jdev.out, "\n", &ctx); l; l = strtok_r(NULL, "\n", &ctx))
            if (split(l, f, 2) == 2) {
                if (!strcmp(f[0], "wifi")) { have_card = 1; radio = strcmp(f[1], "unavailable") != 0; }
                if (!strcmp(f[0], "ethernet") && !strcmp(f[1], "connected")) wired = 1;
            }
        jdev.state = JOB_IDLE;
    }
    if (jlist.state == JOB_DONE) {
        char keep[132] = "";
        if (sel < nnets) strcpy(keep, nets[sel].ssid);
        int n = 0;
        joined[0] = 0;
        for (l = strtok_r(jlist.out, "\n", &ctx); l && n < 120; l = strtok_r(NULL, "\n", &ctx)) {
            if (split(l, f, 4) < 4 || !f[3][0]) continue;
            int used = f[0][0] == '*', sig = atoi(f[1]), i;
            for (i = 0; i < n && strcmp(nets[i].ssid, f[3]); i++) {}
            if (i == n) { memset(&nets[n++], 0, sizeof(Net)); snprintf(nets[i].ssid, 132, "%s", f[3]); }
            if (sig > nets[i].sig || used) { nets[i].sig = sig; snprintf(nets[i].sec, 48, "%s", f[2]); }
            nets[i].used |= used;
            if (used) strcpy(joined, f[3]);
        }
        if (jlist.code == 0) {
            nnets = n;
            for (int i = 0; i < n; i++) {
                nets[i].saved = 0;
                for (int k = 0; k < nsaved; k++) nets[i].saved |= !strcmp(saved[k], nets[i].ssid);
            }
            qsort(nets, n, sizeof(Net), by_signal);
            for (int i = 0; i < n; i++) if (keep[0] && !strcmp(nets[i].ssid, keep)) sel = i;
            if (sel >= n) sel = n ? n - 1 : 0;
        }
        jlist.state = JOB_IDLE;
    }
}

/* 0: search if the last time was a while ago, 1: search now, 2: only what the system knows already, which is there at once */
static void refresh(int rescan) {
    const char *a[] = { "nmcli", "-t", "-f", "IN-USE,SIGNAL,SECURITY,SSID", "dev", "wifi", "list", "--rescan", rescan == 2 ? "no" : rescan ? "yes" : "auto", NULL };
    const char *b[] = { "nmcli", "-t", "-f", "TYPE,NAME", "con", "show", NULL };
    const char *c[] = { "nmcli", "-t", "-f", "TYPE,STATE", "dev", NULL };
    if (jsaved.state == JOB_IDLE) job_start(&jsaved, b);
    if (jdev.state == JOB_IDLE) job_start(&jdev, c);
    if (jlist.state == JOB_IDLE) job_start(&jlist, a);
}

static void say(int col, const char *s) { snprintf(msg, sizeof msg, "%s", s); msgcol = col; }

static void join(const Net *n, const char *pw) {
    char t[200];
    if (jact.state != JOB_IDLE) return;
    snprintf(target, sizeof target, "%s", n->ssid);
    snprintf(t, sizeof t, "Connecting to %s ...", n->ssid);
    say(PURPLE, t);
    if (n->saved && !pw) {
        const char *a[] = { "nmcli", "-w", "40", "con", "up", "id", n->ssid, NULL };
        job_start(&jact, a);
    } else if (pw) {                    /* forget an old wrong password first */
        const char *a[] = { "sh", "-c", "nmcli con delete id \"$1\" >/dev/null 2>&1; exec nmcli -w 40 dev wifi connect \"$1\" password \"$2\"", "sh", n->ssid, pw, NULL };
        job_start(&jact, a);
    } else {
        const char *a[] = { "nmcli", "-w", "40", "dev", "wifi", "connect", n->ssid, NULL };
        job_start(&jact, a);
    }
}

static void want_pass(const Net *n, const char *why) {
    mode = ASK;
    snprintf(target, sizeof target, "%s", n->ssid);
    pass[0] = 0;
    if (why) say(LRED, why);
}

static int needs_pass(const Net *n) { return n->sec[0] && strcmp(n->sec, "--") && !strstr(n->sec, "OWE"); }

static void choose(void) {
    if (sel >= nnets || jact.state != JOB_IDLE) return;
    Net *n = &nets[sel];
    if (n->used) say(GREEN, "You're already connected to this one.");
    else if (n->saved || !needs_pass(n)) join(n, NULL);
    else if (strstr(n->sec, "802.1X")) say(LRED, "This one needs a user name: click Advanced.");
    else want_pass(n, NULL);
}

static void finish_action(void) {
    if (jact.state != JOB_DONE) return;
    char *o = jact.out;
    int join_job = !strcmp(jact.argv[0], "sh") || (jact.argv[4] && (!strcmp(jact.argv[4], "up") || !strcmp(jact.argv[4], "wifi")));
    if (jact.code == 0) {
        if (join_job) { char t[200]; snprintf(t, sizeof t, "Connected to %s!", target); say(GREEN, t); }
        else msg[0] = 0;
    } else {
        Net tmp = { 0 }, *n = &tmp;
        snprintf(tmp.ssid, sizeof tmp.ssid, "%s", target);
        if (strstr(o, "ecrets") || strstr(o, "psk") || strstr(o, "key-mgmt") || strstr(o, "802-11-wireless-security")) {
            const char *del[] = { "nmcli", "con", "delete", "id", target, NULL };
            char junk[256];
            run_wait(del, junk, sizeof junk);
            want_pass(n, "Wrong password. Try again.");
        } else if (strstr(o, "No network with SSID")) say(LRED, "That network is out of reach now.");
        else if (strstr(o, "imeout")) say(LRED, "The network didn't answer. Move closer and try again.");
        else if (strstr(o, "No Wi-Fi device")) say(LRED, "No WiFi card found in this PC.");
        else { o[strcspn(o, "\n")] = 0; say(LRED, *o ? o : "That didn't work."); }
    }
    jact.state = JOB_IDLE;
    refresh(0);
}

int wifi_main(int argc, char **argv) {
    (void)argc; (void)argv;
    z_init();
    enum { W = 360, H = 226, ROWS = 11, RH = 14, LY = 24 };
    Win *v = z_open("wifi", "WiFi", -1, -1, W, H, Z_FIXED);
    z_icon(v, "wifi");
    XMapWindow(zd, v->id);
    refresh(2);
    int first = 1;
    long last = z_ms(), clicked = 0;
    Ev e = { .type = EV_TICK };
    for (;;) {
        take_lists();
        if (first && jlist.state == JOB_IDLE) { first = 0; refresh(1); last = z_ms(); }
        finish_action();
        int again = 0;
        ui = mode == LIST ? &e : NULL;
        rect(0, 0, W, H, WHITE);
        char b[200];
        if (msg[0] && mode == LIST) textn(8, 8, msg, (W - 16) / 8, msgcol, CLEAR);
        else if (!have_card) text(8, 8, wired ? "Online by cable. No WiFi card found." : "No WiFi card found in this PC.", wired ? GREEN : LRED, CLEAR);
        else if (!radio) text(8, 8, "WiFi is turned off.", LRED, CLEAR);
        else if (joined[0]) { snprintf(b, sizeof b, "Connected to %s", joined); textn(8, 8, b, (W - 16) / 8, GREEN, CLEAR); }
        else text(8, 8, nnets ? "Pick a network:" : "Looking for networks ...", BLUE, CLEAR);
        frame(4, LY - 4, W - 8, ROWS * RH + 8, BLUE);
        if (mode == LIST && e.type == EV_WHEEL) off -= e.button * 2;
        if (mode == LIST && e.type == EV_KEY) { if (sel < off) off = sel; if (sel >= off + ROWS) off = sel - ROWS + 1; }
        if (off > nnets - ROWS) off = nnets - ROWS;
        if (off < 0) off = 0;
        for (int i = 0; i < ROWS && off + i < nnets; i++) {
            Net *n = &nets[off + i];
            int y = LY + i * RH, k = off + i;
            if (hit(6, y, W - 12, RH)) {
                if (sel == k && z_ms() - clicked < 450) { choose(); again = 1; }
                clicked = z_ms();
                sel = k;
            }
            if (k == sel) rect(6, y, W - 12, RH, HBG);
            int lit = n->sig >= 75 ? 4 : n->sig >= 50 ? 3 : n->sig >= 25 ? 2 : 1;
            int col = n->used ? GREEN : lit > 2 ? BLUE : lit == 2 ? CYAN : LRED;
            for (int q = 0; q < 4; q++) rect(12 + q * 6, y + 9 - q * 2, 5, 2 + q * 2, q < lit ? (k == sel ? HFG : col) : LGRAY);
            textn(44, y + 3, n->ssid, 25, k == sel ? HFG : n->used ? GREEN : BLUE, CLEAR);
            const char *t = n->used ? "connected" : n->saved ? "saved" : needs_pass(n) ? "password" : "open";
            text(W - 14 - ulen(t) * 8, y + 3, t, k == sel ? HFG : n->used ? GREEN : n->saved ? PURPLE : needs_pass(n) ? DGRAY : CYAN, CLEAR);
        }
        int y = LY + ROWS * RH + 10, x = 6, busy = jact.state != JOB_IDLE, on = sel < nnets && nets[sel].used;
        if (on) {
            if (button(x, y, "Disconnect", WHITE, busy ? LGRAY : RED) && !busy) {
                const char *a[] = { "nmcli", "con", "down", "id", nets[sel].ssid, NULL };
                job_start(&jact, a);
                again = 1;
            }
            x += 10 * 8 + 18;
        } else {
            if (button(x, y, "Connect", WHITE, busy || !nnets ? LGRAY : GREEN)) { choose(); again = 1; }
            x += 7 * 8 + 18;
        }
        if (sel < nnets && nets[sel].saved) {
            if (button(x, y, "Forget", WHITE, busy ? LGRAY : PURPLE) && !busy) {
                const char *a[] = { "nmcli", "con", "delete", "id", nets[sel].ssid, NULL };
                job_start(&jact, a);
                again = 1;
            }
            x += 6 * 8 + 18;
        }
        if (button(x, y, "Search again", WHITE, BLUE)) { msg[0] = 0; refresh(1); again = 1; }
        y += 18;
        if (have_card && button(6, y, radio ? "Turn WiFi off" : "Turn WiFi on", WHITE, DGRAY) && !busy) {
            const char *a[] = { "nmcli", "radio", "wifi", radio ? "off" : "on", NULL };
            job_start(&jact, a);
            nnets = 0;
            again = 1;
        }
        if (button(W - 6 - 8 * 8 - 12, y, "Advanced", WHITE, DGRAY)) launch("zterm -T 'Network settings' -e nmtui");

        if (mode == ASK) {
            ui = &e;
            enum { BC = 38, BR = 13 };
            int bx = (W - BC * 8) / 2, by = 44;
            rect(bx + 5, by + 5, BC * 8, BR * 8, BLACK);
            box(bx, by, BC, BR, "Password", PURPLE, WHITE);
            snprintf(b, sizeof b, "For %s", target);
            textn(bx + 16, by + 16, b, BC - 4, BLUE, CLEAR);
            if (msg[0] && msgcol == LRED) textn(bx + 16, by + 28, msg, BC - 4, LRED, CLEAR);
            frame(bx + 14, by + 40, BC * 8 - 28, 16, BLUE);
            char shown[300] = "";
            int l = strlen(pass), from = l > BC - 7 ? l - (BC - 7) : 0;
            for (int i = from; i < l; i++) { if (show_pass) strncat(shown, pass + i, 1); else strcat(shown, "•"); }
            int cx = text(bx + 19, by + 44, shown, BLACK, CLEAR);
            rect(cx, by + 44, 8, 8, BLUE);
            text(bx + 16, by + 62, show_pass ? "[x] Show it" : "[ ] Show it", over(bx + 16, by + 60, 88, 12) ? RED : DGRAY, CLEAR);
            if (hit(bx + 16, by + 60, 88, 12)) { show_pass = !show_pass; again = 1; }
            int ok = l >= 8 || l == 5, go = button(bx + 16, by + 78, "Connect", WHITE, ok ? GREEN : LGRAY), no = button(bx + 96, by + 78, "Go back", WHITE, DGRAY);
            no |= hit(bx + (BC - 5) * 8, by, 24, 8);
            if (e.type == EV_KEY) {
                if (e.key == XK_Return) go = 1;
                else if (e.key == XK_Escape) no = 1;
                else if (e.key == XK_BackSpace) { if (l) pass[l - 1] = 0; again = 1; }
                else if (e.ch && l < 64) { pass[l] = e.ch; pass[l + 1] = 0; again = 1; }
            }
            if (go && !ok) { say(LRED, "WiFi passwords have at least 8 characters."); again = 1; }
            else if (go) {
                Net n = { 0 };
                strcpy(n.ssid, target);
                mode = LIST;
                join(&n, pass);
                memset(pass, 0, sizeof pass);
                again = 1;
            } else if (no) { mode = LIST; msg[0] = 0; again = 1; }
        } else if (e.type == EV_KEY) {
            if (e.key == XK_Escape) return 0;
            if (e.key == XK_Down && sel < nnets - 1) sel++;
            if (e.key == XK_Up && sel > 0) sel--;
            if (e.key == XK_Return) choose();
            if (sel < off) off = sel;
            if (sel >= off + ROWS) off = sel - ROWS + 1;
            again = 1;
        }
        ui = NULL;
        z_present(v);
        if (e.type == EV_CLOSE) return 0;
        if (again) { e.type = EV_TICK; continue; }
        if (z_ms() - last > 4000) { refresh(0); last = z_ms(); }
        int working = jact.state != JOB_IDLE || jlist.state != JOB_IDLE || jdev.state != JOB_IDLE;
        z_next(working ? 80 : 500, &e);
    }
}
