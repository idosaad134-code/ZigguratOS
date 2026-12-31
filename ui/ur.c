/* Ur Maker: draw 16 x 16 pictures, build levels with them, press Play. The game becomes a Ziggurat Script program. */
#include "z16.h"
#include <ctype.h>
#include <unistd.h>

enum { NS = 12, MH = 11, MAXW = 80, MAXL = 12 };
static const struct { char c; const char *name, *what; } role[NS] = {
    { '@', "Hero", "This is you. Put one in every level." }, { '#', "Wall", "Nobody gets through." }, { '=', "Plank", "Stand on it, jump up through it." }, { 'o', "Gem", "Collect them for points." },
    { 'e', "Foe", "Walks around. Jump on its head!" }, { '^', "Spikes", "Ouch." }, { 'D', "Gate", "The way to the next level." }, { 'k', "Key", "Opens one lock." },
    { 'L', "Lock", "A wall, until you bring a key." }, { 's', "Spring", "Throws you high up." }, { 'h', "Heart", "One more life." }, { '*', "Plant", "Just looks nice." } };
static uint8_t pic[NS][16][16], undo[NS][16][16], clip[16][16];
static char map[MAXL][MH][MAXW + 1];
static int mw[MAXL], nl = 1, lev, side = 1, back = 1, lives = 3, collect = 1, dirty, has_clip;
static char name_[60] = "My game", speed[12] = "1.5", path[1200], note[200];

static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : CLEAR; }
static char hexc(int v) { return v == CLEAR ? '.' : "0123456789ABCDEF"[v & 15]; }

static void empty_level(int l) { mw[l] = 30; for (int y = 0; y < MH; y++) { memset(map[l][y], y == MH - 1 ? '#' : '.', MAXW); map[l][y][mw[l]] = 0; } map[l][MH - 2][2] = '@'; map[l][MH - 2][27] = 'D'; }

static int load(const char *p) {
    FILE *f = fopen(p, "r");
    char l[300];
    int s = -1, row = 0, m = -1;
    if (!f || !fgets(l, sizeof l, f) || strncmp(l, "URGAME", 6)) { if (f) fclose(f); return 0; }
    nl = 0;
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0;
        if (!strncmp(l, "sprite ", 7)) { for (s = 0; s < NS && role[s].c != l[7]; s++) {} row = 0; m = -1; if (s < NS) memset(pic[s], CLEAR, 256); continue; }
        if (!strncmp(l, "level", 5)) { m = nl < MAXL ? nl++ : -1; row = 0; s = -1; continue; }
        if (s >= 0 && s < NS && row < 16 && strlen(l) == 16) { for (int x = 0; x < 16; x++) pic[s][row][x] = hexv(l[x]); row++; continue; }
        if (m >= 0 && row < MH && l[0]) { snprintf(map[m][row], MAXW + 1, "%s", l); mw[m] = strlen(map[m][0]); row++; continue; }
        char *e = strchr(l, '=');
        if (!e || s >= 0 || m >= 0) continue;
        *e++ = 0;
        if (!strcmp(l, "name")) snprintf(name_, sizeof name_, "%s", e);
        if (!strcmp(l, "side")) side = atoi(e);
        if (!strcmp(l, "back")) back = atoi(e) & 15;
        if (!strcmp(l, "lives")) lives = atoi(e);
        if (!strcmp(l, "speed")) snprintf(speed, sizeof speed, "%s", e);
        if (!strcmp(l, "collect")) collect = atoi(e);
    }
    fclose(f);
    if (!nl) { nl = 1; empty_level(0); }
    for (int i = 0; i < nl; i++) for (int y = 0; y < MH; y++) { int k = strlen(map[i][y]); while (k < mw[i]) map[i][y][k++] = '.'; map[i][y][mw[i]] = 0; }
    lev = dirty = 0;
    return 1;
}

static int write_to(const char *p) {
    FILE *f = fopen(p, "w");
    if (!f) return 0;
    fprintf(f, "URGAME 1\nname=%s\nside=%d\nback=%d\nlives=%d\nspeed=%s\ncollect=%d\n", name_, side, back, lives, speed, collect);
    for (int s = 0; s < NS; s++) { fprintf(f, "sprite %c %s\n", role[s].c, role[s].name); for (int y = 0; y < 16; y++) { for (int x = 0; x < 16; x++) fputc(hexc(pic[s][y][x]), f); fputc('\n', f); } }
    for (int l = 0; l < nl; l++) { fprintf(f, "level %d\n", l + 1); for (int y = 0; y < MH; y++) fprintf(f, "%s\n", map[l][y]); }
    return fclose(f) == 0;
}
static int save(int as) {
    char p[1200];
    snprintf(p, sizeof p, "%s", path);
    if (as || !p[0]) { snprintf(p, sizeof p, "%s/Documents/%s.ur", home_dir(), name_); if (!ask_file("Save game", p, sizeof p, 1, ".ur")) return 0; }
    if (!write_to(p)) { ask("Save game", "game", "It can't be saved there.", "OK", NULL, NULL); return 0; }
    strcpy(path, p);
    dirty = 0;
    strcpy(note, "Saved.");
    return 1;
}
static int may_leave(void) { if (!dirty) return 1; int k = ask("Save?", "game", "This game has changes that are not saved yet.", "Save", "Throw away", "Go back"); return k == 1 || (k == 0 && save(0)); }

static int program(const char *p) {             /* turns the game into a program */
    FILE *f = fopen(p, "w"), *e = fopen("/usr/local/share/ziggurat/ur/engine.zs", "r");
    char b[4096];
    size_t k;
    if (!f || !e) { if (f) fclose(f); if (e) fclose(e); return 0; }
    fprintf(f, "// %s: a game made with Ur Maker.\nSTR name = \"", name_);
    for (char *c = name_; *c; c++) { if (*c == '"' || *c == '\\') fputc('\\', f); fputc(*c, f); }
    fprintf(f, "\"; INT side = %s; INT back = %d; INT lives = %d; FLOAT speed = %s; INT collect = %s;\nMAP pic = {\n", side ? "TRUE" : "FALSE", back, lives, speed, collect ? "TRUE" : "FALSE");
    for (int s = 0; s < NS; s++) { fprintf(f, "    \"%c\": SPRITE([", role[s].c); for (int y = 0; y < 16; y++) { fputs(y ? ", \"" : "\"", f); for (int x = 0; x < 16; x++) fputc(hexc(pic[s][y][x]), f); fputc('"', f); } fprintf(f, "])%s\n", s < NS - 1 ? "," : ""); }
    fputs("};\nLIST levels = [\n", f);
    for (int l = 0; l < nl; l++) { fputs("    [", f); for (int y = 0; y < MH; y++) fprintf(f, "%s\"%s\"", y ? ",\n     " : "", map[l][y]); fprintf(f, "]%s\n", l < nl - 1 ? "," : ""); }
    fputs("];\n\n", f);
    while ((k = fread(b, 1, sizeof b, e)) > 0) fwrite(b, 1, k, f);
    fclose(e);
    return fclose(f) == 0;
}
static int ready(void) {
    for (int l = 0; l < nl; l++) { int h = 0, g = 0; for (int y = 0; y < MH; y++) for (int x = 0; x < mw[l]; x++) { h += map[l][y][x] == '@'; g += map[l][y][x] == 'D'; }
        if (h != 1 || !g) { char m[200]; snprintf(m, sizeof m, "Level %d needs %s.", l + 1, h != 1 ? "exactly one hero" : "a gate, so that it can be finished"); ask("Ur Maker", "game", m, "OK", NULL, NULL); lev = l; return 0; } }
    return 1;
}

static void draw_pic(int s, int x, int y, int k, int bg) { for (int j = 0; j < 16; j++) for (int i = 0; i < 16; i++) { int c = pic[s][j][i]; if (c != CLEAR) rect(x + i * k, y + j * k, k, k, VGAC(c)); else if (bg >= 0) rect(x + i * k, y + j * k, k, k, VGAC(bg)); } }
static void fill(int s, int x, int y, int from, int to) { if (x < 0 || y < 0 || x > 15 || y > 15 || pic[s][y][x] != from || from == to) return; pic[s][y][x] = to; fill(s, x + 1, y, from, to); fill(s, x - 1, y, from, to); fill(s, x, y + 1, from, to); fill(s, x, y - 1, from, to); }

int ur_main(int argc, char **argv) {
    static const char *const names[] = { "Draw", "Build", "Rules", NULL };
    const char *demo = "/usr/local/share/ziggurat/ur/demo.ur";
    memset(pic, CLEAR, sizeof pic);
    empty_level(0);
    if (argc > 1 && full_path(argv[1], path, sizeof path)) { if (!load(path)) { z_init(); ask("Ur Maker", "game", "This is not a game from Ur Maker.", "OK", NULL, NULL); return 1; } }
    else { load(demo); path[0] = 0; }
    enum { W = 500, H = 292 };
    Win *v = z_app("ur", "Ur Maker", "game", W, H, Z_FIXED);
    int tab = 0, sel = 0, col = 14, fillmode = 0, off = 0, paint = 0, tiles = 1;
    Field nm;
    field_set(&nm, name_);
    char was[300] = "", t[300];
    Ev e = { .type = EV_TICK };
    for (;;) {
        int act = 0, x = 176;
        zg = v;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        if (e.type == EV_KEY && tab == 2 && !CTRL(&e)) { if (field_key(&nm, &e)) { snprintf(name_, sizeof name_, "%.40s", nm.s); dirty = 1; } }
        int tb = tabs(6, 4, names, tab);
        if (tb != tab) { tab = tb; note[0] = 0; }
        if (tool(&x, 3, "Play F5", RED)) act = 1;
        if (tool(&x, 3, "New", PURPLE)) act = 2;
        if (tool(&x, 3, "Open", BLUE)) act = 3;
        if (tool(&x, 3, "Save", GREEN)) act = 4;
        if (tool(&x, 3, "Make app", DGRAY)) act = 5;
        rect(0, 18, W, 1, BLUE);
        if (tab == 0) {
            for (int i = 0; i < NS; i++) {
                int px = 8 + i % 3 * 48, py = 26 + i / 3 * 56, o = over(px, py, 44, 52);
                if (i == sel || o) rect(px - 1, py - 1, 46, 54, i == sel ? HBG : LGRAY);
                rect(px + 5, py + 2, 34, 34, VGAC(back));
                draw_pic(i, px + 6, py + 3, 2, -1);
                text(px + 22 - (int)strlen(role[i].name) * 4, py + 41, role[i].name, i == sel ? HFG : BLUE, CLEAR);
                if (hit(px, py, 44, 52)) sel = i;
            }
            enum { GX = 160, GY = 26, Z = 13 };
            for (int j = 0; j < 16; j++) for (int i = 0; i < 16; i++) { int c = pic[sel][j][i], X = GX + i * Z, Y = GY + j * Z; rect(X, Y, Z - 1, Z - 1, c == CLEAR ? (i + j) & 1 ? LGRAY : WHITE : VGAC(c)); if (c == CLEAR && (i + j) & 1) shade(X, Y, Z - 1, Z - 1, WHITE); }
            frame(GX - 2, GY - 2, 16 * Z + 3, 16 * Z + 3, BLUE);
            int gx = (ui_mx - GX) / Z, gy = (ui_my - GY) / Z, in = over(GX, GY, 16 * Z, 16 * Z);
            if (e.type == EV_DOWN && in) { memcpy(undo, pic, sizeof pic); paint = e.button; if (fillmode && e.button == 1) { fill(sel, gx, gy, pic[sel][gy][gx], col); paint = 0; dirty = 1; } }
            if (e.type == EV_UP) paint = 0;
            if (paint && in && (e.type == EV_DOWN || e.type == EV_MOVE)) { pic[sel][gy][gx] = paint == 1 ? col : CLEAR; dirty = 1; }
            if (e.type == EV_DOWN && e.button == 2 && in && pic[sel][gy][gx] != CLEAR) col = pic[sel][gy][gx];
            for (int i = 0; i < 17; i++) { int X = 380 + i % 4 * 27, Y = 26 + i / 4 * 22, c = i < 16 ? i : CLEAR; if (i < 16) rect(X, Y, 24, 19, VGAC(i)); else { shade(X, Y, 78, 19, LGRAY); text(X + 6, Y + 6, "see-through", BLUE, CLEAR); } frame(X, Y, i < 16 ? 24 : 105, 19, col == c ? RED : BLUE); if (col == c) frame(X + 1, Y + 1, (i < 16 ? 24 : 105) - 2, 17, RED); if (hit(X, Y, i < 16 ? 24 : 105, 19)) col = c; }
            int bx = 380, by = 142;
            if (check(bx, by, "Fill areas", fillmode)) fillmode = !fillmode;
            bx = 378;
            if (tool(&bx, by + 16, "Undo", BLUE)) { uint8_t q[NS][16][16]; memcpy(q, pic, sizeof q); memcpy(pic, undo, sizeof q); memcpy(undo, q, sizeof q); }
            if (tool(&bx, by + 16, "Clear", RED)) { memcpy(undo, pic, sizeof pic); memset(pic[sel], CLEAR, 256); dirty = 1; }
            bx = 378;
            if (tool(&bx, by + 32, "Mirror", PURPLE)) { memcpy(undo, pic, sizeof pic); for (int j = 0; j < 16; j++) for (int i = 0; i < 8; i++) { uint8_t q = pic[sel][j][i]; pic[sel][j][i] = pic[sel][j][15 - i]; pic[sel][j][15 - i] = q; } dirty = 1; }
            bx = 378;
            if (tool(&bx, by + 48, "Copy", DGRAY)) { memcpy(clip, pic[sel], 256); has_clip = 1; }
            if (tool(&bx, by + 48, "Paste", has_clip ? DGRAY : LGRAY) && has_clip) { memcpy(undo, pic, sizeof pic); memcpy(pic[sel], clip, 256); dirty = 1; }
            snprintf(note, sizeof note, "%s: %s", role[sel].name, role[sel].what);
            int k = (z_ms() / 300) % 2;
            rect(380, 212, 105, 34, VGAC(back)); for (int i = 0; i < 6; i++) draw_pic(1, 380 + i * 16 + 4, 230, 1, -1); draw_pic(sel, 412, sel == 0 || sel == 4 ? 214 - k : 214, 1, -1); draw_pic(0, 442, 214 - k, 1, -1);
        } else if (tab == 1) {
            enum { VX = 60, VY = 26, VW = 27 };
            for (int i = 0; i < NS + 1; i++) { int px = 6 + i % 2 * 25, py = 26 + i / 2 * 25, on = tiles == i; rect(px, py, 22, 22, on ? HBG : WHITE); frame(px, py, 22, 22, on ? RED : BLUE); if (i < NS) { rect(px + 3, py + 3, 16, 16, VGAC(back)); draw_pic(i, px + 3, py + 3, 1, -1); } else { line(px + 5, py + 5, px + 16, py + 16, RED); line(px + 16, py + 5, px + 5, py + 16, RED); } if (hit(px, py, 22, 22)) tiles = i; }
            int mx = mw[lev] - VW;
            if (e.type == EV_WHEEL) off -= e.button * 3;
            if (e.type == EV_KEY) off += (e.key == XK_Right) - (e.key == XK_Left);
            off = off > mx ? mx : off; off = off < 0 ? 0 : off;
            rect(VX, VY, VW * 16, MH * 16, VGAC(back));
            for (int j = 0; j < MH; j++) for (int i = 0; i < VW && off + i < mw[lev]; i++) {
                char c = map[lev][j][off + i];
                int s = 0;
                while (s < NS && role[s].c != c) s++;
                if (s < NS) draw_pic(s, VX + i * 16, VY + j * 16, 1, -1); else pset(VX + i * 16, VY + j * 16, VGAC(back == 8 ? 7 : 8));
            }
            frame(VX - 1, VY - 1, VW * 16 + 2, MH * 16 + 2, BLUE);
            int cx = (ui_mx - VX) / 16 + off, cy = (ui_my - VY) / 16, in = over(VX, VY, VW * 16, MH * 16) && cx < mw[lev];
            if (e.type == EV_DOWN && in) paint = e.button;
            if (e.type == EV_UP) paint = 0;
            if (paint && in && (e.type == EV_DOWN || e.type == EV_MOVE)) {
                char c = paint == 1 && tiles < NS ? role[tiles].c : '.';
                if (c == '@') for (int j = 0; j < MH; j++) for (int i = 0; i < mw[lev]; i++) if (map[lev][j][i] == '@') map[lev][j][i] = '.';     /* there is only one hero */
                if (map[lev][cy][cx] != c) { map[lev][cy][cx] = c; dirty = 1; }
            }
            if (in) { frame(VX + (cx - off) * 16, VY + cy * 16, 16, 16, HBG); if (tiles < NS && !paint) draw_pic(tiles, VX + (cx - off) * 16, VY + cy * 16, 1, -1); }
            if (mx > 0) { int k = VW * 16 * VW / mw[lev], X = VX + (VW * 16 - k) * off / mx; rect(VX, VY + MH * 16 + 3, VW * 16, 6, LGRAY); rect(X, VY + MH * 16 + 3, k, 6, BLUE); if ((e.type == EV_DOWN || (e.type == EV_MOVE && e.mods & Button1Mask)) && over(VX - 8, VY + MH * 16 + 1, VW * 16 + 16, 10)) off = (e.x - VX - k / 2) * mx / (VW * 16 - k); }
            int by = VY + MH * 16 + 14, bx = VX;
            if (tool(&bx, by, "◄", lev ? BLUE : LGRAY) && lev) { lev--; off = 0; }
            snprintf(t, sizeof t, "Level %d of %d", lev + 1, nl);
            text(bx + 4, by + 3, t, PURPLE, CLEAR);
            bx += strlen(t) * 8 + 10;
            if (tool(&bx, by, "►", lev < nl - 1 ? BLUE : LGRAY) && lev < nl - 1) { lev++; off = 0; }
            if (tool(&bx, by, "Add", nl < MAXL ? GREEN : LGRAY) && nl < MAXL) { empty_level(nl); lev = nl++; off = 0; dirty = 1; }
            if (tool(&bx, by, "Remove", nl > 1 ? RED : LGRAY) && nl > 1 && ask("Ur Maker", "game", "Remove this level?", "Remove", "Keep", NULL) == 0) { memmove(map[lev], map[lev + 1], sizeof map[0] * (MAXL - 1 - lev)); memmove(mw + lev, mw + lev + 1, sizeof *mw * (MAXL - 1 - lev)); nl--; if (lev >= nl) lev = nl - 1; dirty = 1; e.type = EV_TICK; continue; }
            if (tool(&bx, by, "Longer", mw[lev] < MAXW ? CYAN : LGRAY) && mw[lev] < MAXW) { for (int j = 0; j < MH; j++) { memset(map[lev][j] + mw[lev], j == MH - 1 ? '#' : '.', 5); map[lev][j][mw[lev] + 5] = 0; } mw[lev] += 5; dirty = 1; }
            if (tool(&bx, by, "Shorter", mw[lev] > 15 ? CYAN : LGRAY) && mw[lev] > 15) { mw[lev] -= 5; for (int j = 0; j < MH; j++) map[lev][j][mw[lev]] = 0; dirty = 1; }
            snprintf(note, sizeof note, "%s", tiles < NS ? role[tiles].what : "Takes things away. The right mouse button does too.");
        } else {
            text(16, 34, "Name of the game", RED, CLEAR);
            field_draw(&nm, 16, 46, 300, 1, 0);
            text(16, 74, "How you see it", RED, CLEAR);
            if (check(24, 88, "From the side: run and jump", side)) { side = 1; dirty = 1; }
            if (check(24, 102, "From above: walk everywhere", !side)) { side = 0; dirty = 1; }
            text(16, 124, "Speed of the hero", RED, CLEAR);
            static const char *const sp[][2] = { { "1", "Slow" }, { "1.5", "Normal" }, { "2.2", "Fast" } };
            for (int i = 0, bx = 24; i < 3; i++) if (tool(&bx, 136, sp[i][1], !strcmp(speed, sp[i][0]) ? RED : BLUE)) { strcpy(speed, sp[i][0]); dirty = 1; }
            text(16, 160, "Hearts at the start", RED, CLEAR);
            for (int i = 1; i < 10; i++) { int X = 14 + i * 14; text(X, 174, "♥", i <= lives ? LRED : LGRAY, CLEAR); if (hit(X - 3, 170, 14, 14)) { lives = i; dirty = 1; } }
            if (check(24, 196, "The gate opens when all gems are collected", collect)) { collect = !collect; dirty = 1; }
            text(16, 218, "Background", RED, CLEAR);
            for (int i = 0; i < 16; i++) { int X = 24 + i * 20; rect(X, 230, 18, 14, VGAC(i)); frame(X, 230, 18, 14, back == i ? RED : BLUE); if (hit(X, 230, 18, 14)) { back = i; dirty = 1; } }
            icon_big(384, 60, "game", 5);
            snprintf(note, sizeof note, "Your game becomes a program. Open it in Ziggurat Studio to change everything else.");
        }
        rect(0, H - 13, W, 13, BLUE);
        textn(6, H - 10, note, (W - 10) / 8, WHITE, CLEAR);
        z_present(v);
        const char *b = strrchr(path, '/');
        snprintf(t, sizeof t, "Ur Maker  %.100s%s", path[0] ? b + 1 : name_, dirty ? " *" : "");
        if (strcmp(t, was)) { z_title(v, t); strcpy(was, t); }
        if (e.type == EV_KEY) { if (e.key == XK_F5) act = 1; if (CTRL(&e)) act = e.key == XK_s ? 4 : e.key == XK_o ? 3 : e.key == XK_n ? 2 : e.key == XK_q || e.key == XK_w ? 9 : 0; }
        if (e.type == EV_CLOSE) act = 9;
        if (act == 1 && ready()) { char p[200], c[300]; snprintf(p, sizeof p, "/tmp/%d-game.zs", (int)getuid()); if (program(p)) { snprintf(c, sizeof c, "zs %s", p); launch(c); } else ask("Ur Maker", "game", "The game could not be put together.", "OK", NULL, NULL); }
        if (act == 2 && may_leave()) { char keep[NS][16][16]; memcpy(keep, pic, sizeof keep); memcpy(pic, keep, sizeof keep); nl = 1; lev = off = 0; empty_level(0); strcpy(name_, "My game"); field_set(&nm, name_); path[0] = 0; dirty = 0; tab = 1; }
        if (act == 3 && may_leave()) { char p[1200]; snprintf(p, sizeof p, "%s/Documents", home_dir()); if (ask_file("Open game", p, sizeof p, 0, ".ur")) { if (load(p)) { strcpy(path, p); field_set(&nm, name_); } else ask("Ur Maker", "game", "This is not a game from Ur Maker.", "OK", NULL, NULL); } }
        if (act == 4) save(0);
        if (act == 5 && ready()) {
            char p[1300], d[700], m[400], id[60];
            int k = 0;
            for (char *c = name_; *c && k < 50; c++) id[k++] = isalnum((unsigned char)*c) ? *c : '-';
            id[k] = 0;
            snprintf(p, sizeof p, "%s/Documents/%s.zs", home_dir(), id);
            snprintf(d, sizeof d, "mkdir -p '%s/.local/share/applications'", home_dir());
            if (system(d)) {}
            snprintf(d, sizeof d, "%s/.local/share/applications/ur-%s.desktop", home_dir(), id);
            FILE *f = program(p) ? fopen(d, "w") : NULL;
            if (f) { char *q = quote(p); fprintf(f, "[Desktop Entry]\nType=Application\nName=%s\nExec=zs %s\nX-Ziggurat-Icon=game\n", name_, q); free(q); fclose(f); snprintf(m, sizeof m, "%s is in the MENU now. The program is %s.zs in Documents: you can change it in Ziggurat Studio, or give it to friends.", name_, id); ask("Make app", "game", m, "OK", NULL, NULL); }
        }
        if (act == 9 && may_leave()) return 0;
        if (act || e.type == EV_DOWN || e.type == EV_KEY) { e.type = EV_TICK; continue; }
        z_next(tab == 0 ? 300 : 1000, &e);
    }
}
