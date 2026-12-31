/* Caravan: sends files between ZigguratOS computers on the same network. Nothing arrives without a yes on the other side.
 * Finding each other: a small UDP message to everybody every two seconds. Files: one TCP connection for each.
 *   sender:   ZIGC1\n name-of-pc \n file name \n size \n      then waits for one letter: Y or N
 *   then:     the bytes, then a 16-digit check number; the receiver answers K when it matches */
#include "z16.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

enum { PORT = 5770, MAXP = 16 };
typedef struct { char name[60], ip[20]; long seen; } Peer;
static Peer peer[MAXP];
static int np;
static char me[60];
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;

typedef struct { int on, up; char who[60], file[256], note[160]; long long size, done; int bad, over; long at; } Move;
static Move mv[8];                              /* what is moving or has just moved */
static int nm;
/* the question a waiting sender has; the window answers it */
static struct { int state; char who[60], file[256]; long long size; } want;     /* 0 nothing, 1 asking, 2 yes, 3 no */

static uint64_t mix(uint64_t h, const unsigned char *b, ssize_t n) { for (ssize_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ULL; return h; }

static Move *begin(int up, const char *who, const char *file, long long size) {
    pthread_mutex_lock(&mu);
    if (nm == 8) { int k = 0; while (k < 7 && !mv[k].over) k++; memmove(mv + k, mv + k + 1, sizeof *mv * (7 - k)); nm = 7; }
    Move *m = &mv[nm++];
    memset(m, 0, sizeof *m);
    m->on = 1; m->up = up; m->size = size; m->at = z_ms();
    snprintf(m->who, sizeof m->who, "%s", who);
    snprintf(m->file, sizeof m->file, "%s", file);
    pthread_mutex_unlock(&mu);
    return m;
}
static void finish(const char *file, int up, const char *note, int bad) {
    pthread_mutex_lock(&mu);
    for (int i = nm - 1; i >= 0; i--) if (!mv[i].over && mv[i].up == up && !strcmp(mv[i].file, file)) { mv[i].over = 1; mv[i].bad = bad; snprintf(mv[i].note, sizeof mv[i].note, "%s", note); break; }
    pthread_mutex_unlock(&mu);
}
static void moved(const char *file, int up, long long done) {
    pthread_mutex_lock(&mu);
    for (int i = nm - 1; i >= 0; i--) if (!mv[i].over && mv[i].up == up && !strcmp(mv[i].file, file)) { mv[i].done = done; break; }
    pthread_mutex_unlock(&mu);
}

static int read_line(int s, char *b, int cap) {
    int n = 0;
    char c;
    while (n < cap - 1 && read(s, &c, 1) == 1) { if (c == '\n') { b[n] = 0; return 1; } b[n++] = c; }
    return 0;
}
static int all(int s, const void *b, size_t n) { const char *p = b; while (n) { ssize_t k = write(s, p, n); if (k <= 0) return 0; p += k; n -= k; } return 1; }

typedef struct { char ip[20], path[1200], who[60]; } Task_;
static void *sender(void *v) {
    Task_ *t = v;
    const char *file = strrchr(t->path, '/') ? strrchr(t->path, '/') + 1 : t->path;
    struct stat st;
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(PORT) };
    char h[600], buf[65536];
    int f = open(t->path, O_RDONLY | O_CLOEXEC), s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (f < 0 || fstat(f, &st) || !S_ISREG(st.st_mode)) { begin(1, t->who, file, 0); finish(file, 1, "This file can't be read.", 1); goto out; }
    begin(1, t->who, file, st.st_size);
    inet_pton(AF_INET, t->ip, &a.sin_addr);
    struct timeval tv = { 90, 0 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    if (connect(s, (struct sockaddr *)&a, sizeof a)) { finish(file, 1, "That PC doesn't answer.", 1); goto out; }
    snprintf(h, sizeof h, "ZIGC1\n%s\n%s\n%lld\n", me, file, (long long)st.st_size);
    char c = 0;
    if (!all(s, h, strlen(h)) || read(s, &c, 1) != 1 || c != 'Y') { finish(file, 1, c == 'N' ? "They said no." : "No answer.", 1); goto out; }
    uint64_t sum = 14695981039346656037ULL;
    long long done = 0;
    ssize_t k;
    long last = 0;
    while ((k = read(f, buf, sizeof buf)) > 0) { sum = mix(sum, (unsigned char *)buf, k); if (!all(s, buf, k)) { finish(file, 1, "The connection broke.", 1); goto out; } done += k; if (z_ms() - last > 60) { moved(file, 1, done); last = z_ms(); } }
    snprintf(h, sizeof h, "%016llx", (unsigned long long)sum);
    moved(file, 1, done);
    if (all(s, h, 16) && read(s, &c, 1) == 1 && c == 'K') finish(file, 1, "Arrived.", 0); else finish(file, 1, "It arrived damaged. Send it again.", 1);
out:
    if (f >= 0) close(f);
    if (s >= 0) close(s);
    free(t);
    return NULL;
}

static void safe_name(char *s) { for (char *p = s; *p; p++) if (*p == '/' || (unsigned char)*p < 32) *p = '-'; while (*s == '.') *s = '-'; if (!*s) strcpy(s, "file"); }

static void receive(int s) {
    char l[300], who[60], file[256], to[1500], part[1600], buf[65536];
    long long size;
    if (!read_line(s, l, sizeof l) || strcmp(l, "ZIGC1") || !read_line(s, who, sizeof who) || !read_line(s, file, sizeof file) || !read_line(s, l, sizeof l)) return;
    size = atoll(l);
    safe_name(file);
    if (size < 0) return;
    pthread_mutex_lock(&mu);
    want.state = 1; want.size = size;
    strcpy(want.who, who);
    strcpy(want.file, file);
    pthread_mutex_unlock(&mu);
    int yes = 0;
    for (int i = 0; i < 800; i++) { usleep(100000); pthread_mutex_lock(&mu); int st = want.state; pthread_mutex_unlock(&mu); if (st == 2) yes = 1; if (st != 1) break; }
    pthread_mutex_lock(&mu); want.state = 0; pthread_mutex_unlock(&mu);
    if (!all(s, yes ? "Y" : "N", 1) || !yes) return;
    snprintf(to, sizeof to, "%s/Downloads/%s", home_dir(), file);
    const char *dot = strrchr(file, '.');
    for (int i = 2; !access(to, F_OK); i++) snprintf(to, sizeof to, "%s/Downloads/%.*s %d%s", home_dir(), dot && dot != file ? (int)(dot - file) : (int)strlen(file), file, i, dot && dot != file ? dot : "");
    snprintf(part, sizeof part, "%s.part", to);
    int f = open(part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    begin(0, who, file, size);
    if (f < 0) { finish(file, 0, "It can't be saved in Downloads.", 1); return; }
    uint64_t sum = 14695981039346656037ULL;
    long long left = size;
    long last = 0;
    while (left > 0) {
        ssize_t k = read(s, buf, left < (long long)sizeof buf ? left : (long long)sizeof buf);
        if (k <= 0) break;
        if (!all(f, buf, k)) { left = -1; break; }
        sum = mix(sum, (unsigned char *)buf, k);
        left -= k;
        if (z_ms() - last > 60) { moved(file, 0, size - left); last = z_ms(); }
    }
    char got[17] = "", mine[20];
    int n = 0;
    while (left == 0 && n < 16) { ssize_t k = read(s, got + n, 16 - n); if (k <= 0) break; n += k; }
    snprintf(mine, sizeof mine, "%016llx", (unsigned long long)sum);
    close(f);
    if (left == 0 && !strcmp(got, mine)) { if (rename(part, to)) {} all(s, "K", 1); moved(file, 0, size); finish(file, 0, "Saved in Downloads.", 0); }
    else { unlink(part); all(s, "X", 1); finish(file, 0, left < 0 ? "The stick is full." : "The connection broke.", 1); }
}

static void *door(void *u) {                    /* waits for files */
    (void)u;
    int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), one = 1;
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr.s_addr = INADDR_ANY };
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 4)) return NULL;
    for (;;) {
        int c = accept4(s, NULL, NULL, SOCK_CLOEXEC);
        if (c < 0) { usleep(100000); continue; }
        struct timeval tv = { 60, 0 };
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        receive(c);
        close(c);
    }
}

static void *crier(void *u) {                   /* says hello to everybody, and listens to who else does */
    (void)u;
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0), one = 1;
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr.s_addr = INADDR_ANY };
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct timeval tv = { 0, 500000 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    if (bind(s, (struct sockaddr *)&a, sizeof a)) return NULL;
    char id[40], msg[120], b[200];
    snprintf(id, sizeof id, "%d-%ld", (int)getpid(), z_ms());
    snprintf(msg, sizeof msg, "ZIGHELLO %s %s", id, me);
    long next = 0;
    for (;;) {
        if (z_ms() > next) {
            struct ifaddrs *l, *i;
            if (!getifaddrs(&l)) {
                for (i = l; i; i = i->ifa_next)
                    if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && (i->ifa_flags & IFF_BROADCAST) && i->ifa_broadaddr) { struct sockaddr_in t = *(struct sockaddr_in *)i->ifa_broadaddr; t.sin_port = htons(PORT); sendto(s, msg, strlen(msg), 0, (struct sockaddr *)&t, sizeof t); }
                freeifaddrs(l);
            }
            next = z_ms() + 2000;
        }
        struct sockaddr_in f;
        socklen_t fl = sizeof f;
        ssize_t n = recvfrom(s, b, sizeof b - 1, 0, (struct sockaddr *)&f, &fl);
        if (n <= 0) continue;
        b[n] = 0;
        char oid[60], name[80], ip[20];
        if (sscanf(b, "ZIGHELLO %59s %79[^\n]", oid, name) != 2 || !strcmp(oid, id)) continue;
        inet_ntop(AF_INET, &f.sin_addr, ip, sizeof ip);
        pthread_mutex_lock(&mu);
        int k = 0;
        while (k < np && strcmp(peer[k].ip, ip)) k++;
        if (k == np && np < MAXP) np++;
        if (k < MAXP) { snprintf(peer[k].name, 60, "%.59s", name); strcpy(peer[k].ip, ip); peer[k].seen = z_ms(); }
        pthread_mutex_unlock(&mu);
    }
}

static void wall(int open) { launch(open ? "sudo -n /usr/local/lib/ziggurat/firewall caravan open" : "sudo -n /usr/local/lib/ziggurat/firewall caravan close"); }

static void go(const Peer *p, const char *path) {
    Task_ *t = calloc(1, sizeof *t);
    strcpy(t->ip, p->ip);
    strcpy(t->who, p->name);
    snprintf(t->path, sizeof t->path, "%s", path);
    pthread_t h;
    pthread_create(&h, NULL, sender, t);
    pthread_detach(h);
}

int caravan_main(int argc, char **argv) {
    enum { W = 380, H = 250 };
    char load[1200] = "";
    if (argc > 1) full_path(argv[1], load, sizeof load);
    if (gethostname(me, sizeof me)) strcpy(me, "ziggurat");
    signal(SIGPIPE, SIG_IGN);
    Win *v = z_app("caravan", "Caravan", "caravan", W, H, Z_FIXED);
    wall(1);
    pthread_t t;
    pthread_create(&t, NULL, door, NULL);
    pthread_create(&t, NULL, crier, NULL);
    Ev e = { .type = EV_TICK };
    for (;;) {
        int again = 0;
        Peer p[MAXP];
        Move m[8];
        int n = 0, k;
        pthread_mutex_lock(&mu);
        for (int i = 0; i < np; i++) if (z_ms() - peer[i].seen < 9000) p[n++] = peer[i];
        memcpy(m, mv, sizeof m);
        k = nm;
        int q = want.state;
        pthread_mutex_unlock(&mu);
        if (q == 1) {
            char b[500], sz[40];
            snprintf(b, sizeof b, "%.50s wants to send you %.200s (%s). Take it?", want.who, want.file, size_text(want.size, sz));
            play_sound("note");
            int y = ask("Caravan", "caravan", b, "Take it", "No", NULL) == 0;
            pthread_mutex_lock(&mu);
            if (want.state == 1) want.state = y ? 2 : 3;
            pthread_mutex_unlock(&mu);
            again = 1;
        }
        zg = v;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        double tt = z_ms() / 1000.0;            /* a camel walks through the desert */
        for (int y = 0; y < 60; y++) for (int x = 0; x < W; x++) { int d = 44 + 5 * __builtin_sin(x / 40.0) + 2 * __builtin_sin(x / 13.0); pset(x, y, PIC(y > d ? dither(x, y, YELLOW, BROWN, (y - d) / 26.0 + .15) : dither(x, y, LRED, YELLOW, y / 52.0))); }
        for (int i = 0; i < (n < 4 ? n + 1 : 5); i++) { int x = (int)(tt * 14 + i * 44) % (W + 60) - 50; icon_big(x, 17 + ((int)(tt * 4 + i) & 1), "caravan", 2); }
        text(12, 68, "This PC is called", DGRAY, CLEAR);
        text(156, 68, me, RED, CLEAR);
        text(12, 82, load[0] ? "Send to whom?" : "PCs with Caravan open near you:", PURPLE, CLEAR);
        if (load[0]) { textn(124, 82, strrchr(load, '/') + 1, 30, BLUE, CLEAR); }
        for (int i = 0; i < n && i < 4; i++) {
            int y = 94 + i * 18, o = over(12, y, W - 24, 17);
            if (o) rect(12, y, W - 24, 17, HBG);
            icon(16, y, "enki");
            textn(38, y + 5, p[i].name, 22, o ? HFG : BLUE, CLEAR);
            text_right(W - 100, y + 5, p[i].ip, o ? HFG : DGRAY);
            if (button(W - 92, y + 2, "Send ...", WHITE, GREEN) || hit(12, y, W - 110, 17)) {
                char f[1200];
                snprintf(f, sizeof f, "%s", load[0] ? load : home_dir());
                if (load[0] || ask_file("Send which file?", f, sizeof f, 0, "")) go(&p[i], f);
                load[0] = 0;
                again = 1;
            }
        }
        if (!n) { text(20, 98, "Nobody yet. Open Caravan on the other PC too.", DGRAY, CLEAR); text(20, 110, "Both have to be in the same network.", DGRAY, CLEAR); }
        rect(0, 168, W, 1, BLUE);
        for (int i = 0; i < 4 && i < k; i++) {
            Move *x = &m[k - 1 - i];
            int y = 173 + i * 19;
            char b[420], sz[40];
            snprintf(b, sizeof b, "%s %.200s", x->up ? "►" : "◄", x->file);
            textn(8, y, b, 30, BLUE, CLEAR);
            text_right(W - 8, y, size_text(x->size, sz), DGRAY);
            if (x->over) textn(24, y + 9, x->note, 42, x->bad ? RED : GREEN, CLEAR);
            else if (!x->done) textf(24, y + 9, PURPLE, "Waiting for %.20s ...", x->who);
            else { rect(24, y + 10, W - 40, 5, LGRAY); rect(24, y + 10, x->size ? (W - 40) * x->done / x->size : 0, 5, PURPLE); }
        }
        if (!k) text(8, 176, "Files that you get are saved in Downloads.", DGRAY, CLEAR);
        z_present(v);
        if (e.type == EV_CLOSE || (e.type == EV_KEY && e.key == XK_Escape)) { wall(0); return 0; }
        if (again) { e.type = EV_TICK; continue; }
        z_next(120, &e);
    }
}
