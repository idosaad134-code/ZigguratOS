/* Snake. Arrows or WASD to steer, Space to pause. */
#include "z16.h"
#include <time.h>

enum { CW = 26, CH = 18, MAXLEN = CW * CH };
static struct { int x, y; } s[MAXLEN], food;
static int len, dir, queue[3], nq, dead, paused, started, score, best;
static const int DX[] = { 0, 1, 0, -1 }, DY[] = { -1, 0, 1, 0 };

static int on_snake(int x, int y) {
    for (int i = 0; i < len; i++) if (s[i].x == x && s[i].y == y) return 1;
    return 0;
}

static void new_food(void) {
    if (len >= MAXLEN) return;
    do { food.x = rand() % CW; food.y = rand() % CH; } while (on_snake(food.x, food.y));
}

static void reset(void) {
    len = 5;
    for (int i = 0; i < len; i++) { s[i].x = 8 - i; s[i].y = CH / 2; }
    dir = 1;
    nq = dead = paused = started = score = 0;
    new_food();
}

static void load_best(int save) {
    char p[512];
    FILE *f = fopen(data_path("snake-best", p, sizeof p), save ? "w" : "r");
    if (!f) return;
    if (save) fprintf(f, "%d\n", best);
    else if (fscanf(f, "%d", &best) != 1) best = 0;
    fclose(f);
}

static void turn(int d) {
    int from = nq ? queue[nq - 1] : dir;
    started = 1;
    if (paused) paused = 0;
    if (d == from || d == (from + 2) % 4 || nq >= 3) return;
    queue[nq++] = d;
}

static void step(void) {
    if (nq) { dir = queue[0]; nq--; memmove(queue, queue + 1, sizeof(int) * nq); }
    int x = s[0].x + DX[dir], y = s[0].y + DY[dir], eat = x == food.x && y == food.y;
    if (x < 0 || y < 0 || x >= CW || y >= CH) { dead = 1; return; }
    for (int i = 0; i < len - !eat; i++) if (s[i].x == x && s[i].y == y) { dead = 1; return; }
    if (eat && len < MAXLEN) len++;
    memmove(s + 1, s, sizeof s[0] * (len - 1));
    s[0].x = x;
    s[0].y = y;
    if (eat) { score += 10; new_food(); }
}

static void centre(int y, const char *t, int fg) {
    int w = ulen(t) * 8;
    rect((zg->w - w) / 2 - 6, y - 4, w + 12, 16, PIC(BLACK));
    frame((zg->w - w) / 2 - 6, y - 4, w + 12, 16, fg);
    text((zg->w - w) / 2, y, t, fg, CLEAR);
}

int snake_main(int argc, char **argv) {
    (void)argc; (void)argv;
    srand(time(NULL));
    load_best(0);
    reset();
    z_init();
    Win *v = z_open("snake", "Snake", -1, -1, CW * 8, CH * 8 + 12, Z_FIXED);
    z_icon(v, "snake");
    XMapWindow(zd, v->id);
    long next = z_ms();
    char b[64];
    Ev e = { .type = EV_TICK };
    int shown = -1;
    for (;;) {
        ui = &e;
        rect(0, 0, zg->w, zg->h, PIC(BLACK));
        for (int y = 0; y < CH; y++) for (int x = 0; x < CW; x++) pset(x * 8 + 4, y * 8 + 4, PIC(DGRAY));
        for (int i = len - 1; i > 0; i--) {
            rect(s[i].x * 8, s[i].y * 8, 8, 8, PIC(GREEN));
            rect(s[i].x * 8 + 1, s[i].y * 8 + 1, 6, 6, dead ? PIC(DGRAY) : i & 1 ? PIC(YELLOW) : PIC(LGREEN));
        }
        int hx = s[0].x * 8, hy = s[0].y * 8;
        rect(hx - 1, hy - 1, 10, 10, dead ? PIC(LRED) : PIC(LGREEN));
        if (dir & 1) { rect(hx + (dir == 1 ? 5 : 1), hy + 1, 2, 2, PIC(BLACK)); rect(hx + (dir == 1 ? 5 : 1), hy + 5, 2, 2, PIC(BLACK)); }
        else { rect(hx + 1, hy + (dir == 2 ? 5 : 1), 2, 2, PIC(BLACK)); rect(hx + 5, hy + (dir == 2 ? 5 : 1), 2, 2, PIC(BLACK)); }
        if (!dead) rect(hx + 3 + DX[dir] * 6, hy + 3 + DY[dir] * 6, 2, 2, PIC(LRED));
        int fx = food.x * 8, fy = food.y * 8;
        rect(fx + 1, fy + 1, 6, 6, PIC(RED));
        rect(fx, fy + 2, 8, 4, PIC(RED));
        rect(fx + 2, fy + 2, 2, 2, PIC(LRED));
        rect(fx + 4, fy - 1, 2, 2, PIC(GREEN));
        rect(0, CH * 8, zg->w, 12, PIC(BLUE));
        snprintf(b, sizeof b, "Score %d", score);
        text(4, CH * 8 + 2, b, PIC(WHITE), CLEAR);
        snprintf(b, sizeof b, "Best %d", best);
        text(zg->w - 4 - ulen(b) * 8, CH * 8 + 2, b, PIC(YELLOW), CLEAR);
        if (dead) { centre(52, "The snake crashed!", PIC(LRED)); centre(76, "Space: play again", PIC(WHITE)); }
        else if (paused) centre(64, "Paused", PIC(YELLOW));
        else if (!started) { centre(28, "Arrows to steer", PIC(WHITE)); }
        z_present(v);
        if (shown != score) { snprintf(b, sizeof b, "Snake  Score %d", score); z_title(v, b); shown = score; }

        int pace = 125 - score / 50 * 8, playing = started && !paused && !dead;
        if (pace < 55) pace = 55;
        long wait = playing ? next - z_ms() : 1000;
        z_next(wait < 1 ? 1 : wait, &e);
        if (e.type == EV_CLOSE) return 0;
        if (e.type == EV_KEY) {
            KeySym k = e.key;
            int c = e.ch | 32, was = started;
            if (k == XK_Escape || c == 'q') return 0;
            if (dead) { if (k == XK_space || k == XK_Return) reset(); }
            else if (k == XK_Up || c == 'w') turn(0);
            else if (k == XK_Right || c == 'd') turn(1);
            else if (k == XK_Down || c == 's') turn(2);
            else if (k == XK_Left || c == 'a') turn(3);
            else if (k == XK_space || c == 'p') { if (started) paused = !paused; else started = 1; }
            if (!was && started) next = z_ms() + pace;
        }
        if (e.type == EV_DOWN && dead) reset();
        if (e.type == EV_OTHER && e.xe.type == UnmapNotify && started) paused = 1;
        if (playing && z_ms() >= next) {
            step();
            next = z_ms() + pace;
            if (score > best) { best = score; if (!dead) load_best(1); }
        }
    }
}
