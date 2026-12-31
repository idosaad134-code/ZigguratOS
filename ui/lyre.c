/* Lyre: plays music. The strings of the lyre of Ur move with what you hear. mpv does the playing. */
#include "z16.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static char **song;
static int nsong, now = -1, sel, off, loop = 1, mix_up, paused, vol = 100;
static double pos, len;
static char artist[200], title_[200];
static pid_t mpv, rec;
static int sock = -1, ear = -1, ended, loaded;
static char sockname[120];
static float band[16], wave[16];

static void stop_all(void) { if (mpv > 0) kill(mpv, SIGTERM); if (rec > 0) kill(rec, SIGTERM); unlink(sockname); }

static void add(const char *p) {
    for (int i = 0; i < nsong; i++) if (!strcmp(song[i], p)) return;
    song = realloc(song, sizeof *song * (nsong + 1));
    song[nsong++] = strdup(p);
}
static int cmp(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }
static void add_dir(const char *d, int deep) {
    DIR *q = opendir(d);
    struct dirent *e;
    struct stat s;
    char p[1300];
    int from = nsong;
    while (q && (e = readdir(q)) && nsong < 5000) {
        if (e->d_name[0] == '.') continue;
        snprintf(p, sizeof p, "%s/%s", d, e->d_name);
        if (stat(p, &s)) continue;
        if (S_ISDIR(s.st_mode)) { if (deep < 5) add_dir(p, deep + 1); } else if (has_ext(p, SOUNDS)) add(p);
    }
    if (q) closedir(q);
    qsort(song + from, nsong - from, sizeof *song, cmp);
}

static void say(const char *json) { if (sock >= 0 && write(sock, json, strlen(json)) < 0) {} }

static void start_mpv(void) {
    snprintf(sockname, sizeof sockname, "%s/lyre-%d", getenv("XDG_RUNTIME_DIR") ? getenv("XDG_RUNTIME_DIR") : "/tmp", (int)getpid());
    mpv = fork();
    if (mpv == 0) {
        char a[160];
        int nul = open("/dev/null", O_RDWR);
        dup2(nul, 0); dup2(nul, 1); dup2(nul, 2);
        snprintf(a, sizeof a, "--input-ipc-server=%s", sockname);
        execlp("mpv", "mpv", "--no-config", "--idle=yes", "--no-video", "--no-terminal", "--audio-display=no", "--gapless-audio=yes", a, (char *)NULL);
        _exit(1);
    }
    struct sockaddr_un u = { .sun_family = AF_UNIX };
    strcpy(u.sun_path, sockname);
    for (int i = 0; i < 100 && sock < 0; i++) {
        int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (connect(s, (struct sockaddr *)&u, sizeof u) == 0) sock = s; else { close(s); usleep(30000); }
    }
    if (sock < 0) return;
    fcntl(sock, F_SETFL, O_NONBLOCK);
    say("{\"command\":[\"observe_property\",1,\"time-pos\"]}\n{\"command\":[\"observe_property\",2,\"duration\"]}\n{\"command\":[\"observe_property\",3,\"pause\"]}\n{\"command\":[\"observe_property\",4,\"metadata\"]}\n");
}

static void start_ear(void) {                   /* listens to what comes out of the speakers */
    int p[2];
    if (pipe2(p, O_CLOEXEC)) return;
    rec = fork();
    if (rec == 0) {
        dup2(p[1], 1);
        int nul = open("/dev/null", O_RDWR);
        dup2(nul, 0); dup2(nul, 2);
        execlp("parec", "parec", "-d", "@DEFAULT_MONITOR@", "--raw", "--rate=22050", "--channels=1", "--format=s16le", "--latency-msec=30", (char *)NULL);
        _exit(1);
    }
    close(p[1]);
    ear = p[0];
    fcntl(ear, F_SETFL, O_NONBLOCK);
}

static void play(int i) {
    if (i < 0 || i >= nsong) return;
    now = i;
    ended = 0;
    pos = len = 0;
    artist[0] = title_[0] = 0;
    char *q = malloc(strlen(song[i]) * 2 + 80), *o = q + sprintf(q, "{\"command\":[\"loadfile\",\"");
    for (const char *s = song[i]; *s; s++) { if (*s == '"' || *s == '\\') *o++ = '\\'; *o++ = *s; }
    strcpy(o, "\",\"replace\"]}\n{\"command\":[\"set_property\",\"pause\",false]}\n");
    say(q);
    free(q);
    paused = 0;
    loaded = 1;
}
static void next(int by) {
    if (!nsong) return;
    if (mix_up && nsong > 1) { int k; do k = rand() % nsong; while (k == now); play(k); }
    else if (now + by >= nsong && !loop) { say("{\"command\":[\"stop\"]}\n"); loaded = 0; }
    else play((now + by + nsong) % nsong);
}

static void find_str(const char *l, const char *key, char *out, int cap) {
    const char *p = strcasestr(l, key);
    if (!p) return;
    p += strlen(key);
    while (*p == ' ') p++;
    if (*p++ != '"') return;
    int k = 0;
    for (; *p && *p != '"' && k < cap - 5; p++) { if (*p == '\\' && p[1]) p++; out[k++] = *p; }
    out[k] = 0;
}
static void hear(void) {
    static char b[65536];
    static int n;
    ssize_t r;
    while (sock >= 0 && (r = read(sock, b + n, sizeof b - 1 - n)) > 0) {
        n += r;
        b[n] = 0;
        char *l = b, *e;
        while ((e = strchr(l, '\n'))) {
            *e = 0;
            const char *d = strstr(l, "\"data\":");
            if (strstr(l, "\"property-change\"") && d) {
                d += 7;
                if (strstr(l, "\"time-pos\"")) pos = atof(d);
                else if (strstr(l, "\"duration\"")) len = atof(d);
                else if (strstr(l, "\"pause\"")) paused = !strncmp(d, "true", 4);
                else if (strstr(l, "\"metadata\"")) { find_str(d, "\"title\":", title_, sizeof title_); find_str(d, "\"artist\":", artist, sizeof artist); }
            } else if (strstr(l, "\"end-file\"") && strstr(l, "\"eof\"")) ended = 1;
            else if (strstr(l, "\"end-file\"") && strstr(l, "\"error\"")) ended = 2;
            l = e + 1;
        }
        n -= l - b;
        memmove(b, l, n + 1);
        if (n > 60000) n = 0;
    }
}
static void feel(void) {                        /* how strong each pitch range is right now */
    enum { N = 512 };
    static int16_t s[N];
    static int have;
    int16_t t[2048];
    ssize_t r;
    while (ear >= 0 && (r = read(ear, t, sizeof t)) > 0) { int k = r / 2; if (k >= N) { memcpy(s, t + k - N, N * 2); have = N; } else { memmove(s, s + k, (N - k) * 2); memcpy(s + N - k, t, k * 2); have = N; } }
    for (int i = 0; i < 16; i++) {
        double f = 60 * pow(2, i * .5), re = 0, im = 0;
        for (int k = 0; have && k < N; k++) { double a = 2 * M_PI * f * k / 22050, h = .5 - .5 * cos(2 * M_PI * k / N); re += s[k] * h * cos(a); im += s[k] * h * sin(a); }
        double m = sqrt(re * re + im * im) / N / 2200 * (1 + i * .16);
        m = m > 1 ? 1 : m;
        band[i] = m > band[i] ? m : band[i] * .86;
        wave[i] += .9 + i * .12;
    }
}

static const char *song_name(const char *p) { static char b[260]; const char *s = strrchr(p, '/'); snprintf(b, sizeof b, "%s", s ? s + 1 : p); char *d = strrchr(b, '.'); if (d) *d = 0; return b; }

static void lyre(int x, int y, int w, int h) {
    rect(x, y, w, h, PIC(BLACK));
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) if (dither(i, j, 0, 1, .12 + .25 * j / h)) pset(x + i, y + j, PIC(BLUE));
    int cx = x + w / 2, top = y + 14, bot = y + h - 26, hw = 84;
    if (hw > w / 2 - 14) hw = w / 2 - 14;
    /* the sound box with a bull's head, like the golden lyre of Ur */
    for (int j = 0; j < 18; j++) for (int i = -hw - 8; i < hw + 8; i++) pset(cx + i, bot + j, PIC(dither(cx + i, j, BROWN, j < 3 ? YELLOW : BLACK, j < 3 ? 1 : .15 + j / 60.0)));
    for (int i = -hw; i < hw; i += 12) rect(cx + i + 3, bot + 6, 6, 6, PIC((i / 12) & 1 ? LBLUE : WHITE));
    rect(cx - hw - 6, top, 5, bot - top, PIC(BROWN)); rect(cx - hw - 6, top, 2, bot - top, PIC(YELLOW));
    rect(cx + hw + 1, top, 5, bot - top, PIC(BROWN)); rect(cx + hw + 1, top, 2, bot - top, PIC(YELLOW));
    rect(cx - hw - 12, top - 5, 2 * hw + 24, 5, PIC(YELLOW)); rect(cx - hw - 12, top - 1, 2 * hw + 24, 1, PIC(BROWN));
    static const char *const bull[] = { "E.......E", "EE.....EE", ".EEEEEEE.", "..EEEEE..", "..E0E0E..", "..EEEEE..", "..1EEE1..", "..11111..", "...111...", "....1...." };
    for (int j = 0; j < 10; j++) for (int i = 0; i < 9; i++) if (bull[j][i] != '.') rect(cx - hw - 24 + i * 2, bot - 8 + j * 2, 2, 2, PIC(bull[j][i] == 'E' ? YELLOW : bull[j][i] == '0' ? BLACK : LBLUE));
    static const int col[] = { LRED, YELLOW, LGREEN, LCYAN, LBLUE, LPURPLE, WHITE };
    for (int s = 0; s < 14; s++) {
        double a = band[s + 1] * 5.5;
        int sx = cx - hw + 8 + s * (2 * hw - 16) / 13;
        for (int j = top; j < bot; j++) {
            double t = (double)(j - top) / (bot - top), d = sin(t * M_PI) * a;
            int o = d * sin(wave[s + 1] * 2.2);
            if (a > .7) { pset(sx + d, j, PIC(DGRAY)); pset(sx - d, j, PIC(DGRAY)); }
            pset(sx + o, j, PIC(a > .5 ? col[s % 7] : LGRAY));
        }
    }
}

int lyre_main(int argc, char **argv) {
    char p[1200];
    srand(time(NULL));
    for (int i = 1; i < argc; i++) { struct stat s; if (full_path(argv[i], p, sizeof p) && !stat(p, &s)) { if (S_ISDIR(s.st_mode)) add_dir(p, 0); else add(p); } }
    int go = nsong > 0;
    if (nsong == 1) {                           /* the rest of the folder follows */
        char d[1200], *first = strdup(song[0]);
        snprintf(d, sizeof d, "%s", first);
        *strrchr(d, '/') = 0;
        free(song[0]);
        nsong = 0;
        add_dir(d, 9);
        add(first);
        for (int i = 0; i < nsong; i++) if (!strcmp(song[i], first)) sel = i;
        free(first);
    }
    if (!nsong) { snprintf(p, sizeof p, "%s/Music", home_dir()); add_dir(p, 0); }
    Win *v = z_app("lyre", "Lyre", "lyre", 380, 300, 0);
    start_mpv();
    start_ear();
    atexit(stop_all);
    vol = conf_int("lyre-volume", 100);
    char b[400];
    snprintf(b, sizeof b, "{\"command\":[\"set_property\",\"volume\",%d]}\n", vol);
    say(b);
    if (go) play(sel);
    char was[300] = "", t[300];
    Ev e = { .type = EV_TICK };
    for (;;) {
        hear();
        feel();
        if (ended) { ended = 0; next(1); }
        int W = v->w, H = v->h, act = 0, LH = H > 230 ? 112 : 60, y = LH + 34, rows = (H - y - 16) / 13;
        zg = v;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        lyre(0, 0, W, LH);
        char nm[260];
        snprintf(nm, sizeof nm, "%s", now >= 0 && now < nsong && loaded ? title_[0] ? title_ : song_name(song[now]) : nsong ? "Pick a song" : "No music yet: put some in the Music folder.");
        textn(8, 4, nm, (W - 16) / 8, PIC(WHITE), CLEAR);
        if (artist[0] && loaded) textn(8, 14, artist, (W - 16) / 8, PIC(LCYAN), CLEAR);
        int cells = (W - 116) / 8, k = slider(54, LH + 5, cells, len > 0 ? pos * 100 : 0, len > 0 ? len * 100 : 1, PURPLE);
        if (k >= 0 && len > 0) { static long last; pos = k / 100.0; if (z_ms() - last > 60 || e.type == EV_DOWN) { snprintf(b, sizeof b, "{\"command\":[\"seek\",%.2f,\"absolute\"]}\n", pos); say(b); last = z_ms(); } }
        textf(6, LH + 5, BLUE, "%2d:%02d", (int)pos / 60, (int)pos % 60);
        textf(W - 50, LH + 5, BLUE, "%2d:%02d", (int)len / 60, (int)len % 60);
        int x = 6;
        if (tool(&x, LH + 18, "|◄", BLUE)) act = 1;
        if (tool(&x, LH + 18, loaded && !paused ? "Pause" : "Play ", GREEN)) act = 2;
        if (tool(&x, LH + 18, "►|", BLUE)) act = 3;
        if (tool(&x, LH + 18, "Mixed", mix_up ? RED : LGRAY)) mix_up = !mix_up;
        if (tool(&x, LH + 18, "Again", loop ? RED : LGRAY)) loop = !loop;
        if (tool(&x, LH + 18, "Add", PURPLE)) act = 4;
        k = slider(x + 8, LH + 20, (W - x - 20) / 8, vol, 130, CYAN);
        if (k >= 0 && k != vol) { vol = k; snprintf(b, sizeof b, "{\"command\":[\"set_property\",\"volume\",%d]}\n", vol); say(b); snprintf(b, sizeof b, "%d", vol); conf_set("lyre-volume", b); }
        rect(0, y - 1, W, 1, BLUE);
        if (e.type == EV_WHEEL && e.y >= y) off -= e.button * 3;
        if (off > nsong - rows) off = nsong - rows;
        if (off < 0) off = 0;
        for (int i = 0; i < rows && off + i < nsong; i++) {
            int n = off + i, yy = y + 2 + i * 13, s = n == sel;
            if (s) rect(2, yy, W - 14, 13, HBG);
            text(6, yy + 3, n == now && loaded ? "►" : " ", s ? HFG : RED, CLEAR);
            textn(18, yy + 3, song_name(song[n]), (W - 40) / 8, s ? HFG : n == now ? RED : BLUE, CLEAR);
            if (hit(2, yy, W - 14, 13)) { sel = n; if (dblclick()) play(n); }
            if (hit2(2, yy, W - 14, 13)) { sel = n; static const Item m[] = { { .label = "Play" }, { .label = "Take off the list" }, { .label = "Clear the list" }, { NULL } }; int c = popup_here(m); if (c == 0) play(n); if (c == 1) { free(song[n]); memmove(song + n, song + n + 1, sizeof *song * (--nsong - n)); if (now > n) now--; } if (c == 2) { while (nsong) free(song[--nsong]); now = -1; sel = 0; } e.type = EV_TICK; break; }
        }
        vscroll(W - 10, y + 1, rows * 13, nsong, rows, &off);
        textf(6, H - 10, DGRAY, "%d song%s", nsong, nsong == 1 ? "" : "s");
        z_present(v);
        snprintf(t, sizeof t, "Lyre%s%.200s", loaded ? "  " : "", loaded ? nm : "");
        if (strcmp(t, was)) { z_title(v, t); strcpy(was, t); }
        if (e.type == EV_CLOSE) return 0;
        if (e.type == EV_KEY) {
            KeySym q = e.key;
            if (q == XK_space) act = 2; else if (q == XK_n) act = 3; else if (q == XK_p) act = 1;
            else if (q == XK_Down && sel < nsong - 1) sel++; else if (q == XK_Up && sel > 0) sel--;
            else if (q == XK_Return) play(sel);
            else if (q == XK_Right || q == XK_Left) { snprintf(b, sizeof b, "{\"command\":[\"seek\",%d]}\n", q == XK_Right ? 5 : -5); say(b); }
            else if (q == XK_Escape || (CTRL(&e) && (q == XK_q || q == XK_w))) return 0;
            if (sel < off) off = sel;
            if (sel >= off + rows) off = sel - rows + 1;
        }
        if (act == 1) { if (pos > 4) say("{\"command\":[\"seek\",0,\"absolute\"]}\n"); else next(-1); }
        if (act == 2) { if (!loaded) play(now >= 0 ? now : sel); else say("{\"command\":[\"cycle\",\"pause\"]}\n"); }
        if (act == 3) next(1);
        if (act == 4) {
            static const Item m[] = { { .label = "A song ..." }, { .label = "A whole folder ..." }, { NULL } };
            int c = popup_here(m);
            snprintf(p, sizeof p, "%s/Music", home_dir());
            if (c == 0 && ask_file("Add a song", p, sizeof p, 0, SOUNDS)) { add(p); sel = nsong - 1; }
            if (c == 1 && ask_file("Add a folder", p, sizeof p, 0, "/")) add_dir(p, 0);
        }
        ui = NULL;
        z_next(loaded && !paused ? 33 : 200, &e);
    }
}
