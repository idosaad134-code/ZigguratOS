/* The MENU (apps, with a search line that also finds installed programs) and the "Turn off" box. */
#include "z16.h"
#include <ctype.h>
#include <unistd.h>

enum { SHADOW = 5 };

/* Only one of these at a time: opening it again closes it. */
void z_single(const char *name) {
    Atom a = XInternAtom(zd, name, False);
    Window o = XGetSelectionOwner(zd, a);
    if (o) { XKillClient(zd, o); XSync(zd, False); exit(0); }
    XSetSelectionOwner(zd, a, zg->id, CurrentTime);
}

static void let_go(void) {
    XUngrabKeyboard(zd, CurrentTime);
    XUngrabPointer(zd, CurrentTime);
    XSync(zd, False);
}

typedef struct { const char *icon, *name, *what; const char *cmd; const App *app; char file[600]; } Hit;

static int search(const char *q, Hit *h, int max) {
    static App *all;
    static int total = -1;
    int n = 0;
    if (total < 0) total = read_apps(&all);
    for (int pass = 0; pass < 2; pass++)            /* names that start with it come first */
        for (int i = 0; i < nzapps && n < max; i++) {
            const AppInfo *a = &zapps[i];
            const char *in = strcasestr(a->name, q), *in2 = strcasestr(a->what, q);
            int first = in == a->name || (in && in[-1] == ' ');
            if (pass ? (first || (!in && !in2)) : !first) continue;
            h[n++] = (Hit){ a->icon, a->name, a->what, a->cmd, NULL, "" };
        }
    for (int i = 0; i < total && n < max; i++)
        if (strcasestr(all[i].name, q)) h[n++] = (Hit){ all[i].icon[0] ? all[i].icon : "tablet", all[i].name, "Installed program", NULL, &all[i], "" };
    if (strlen(q) > 2 && n < max) {                 /* and files at home */
        static char o[8192];
        char *s = quote(q), *ctx;
        sh_out(o, sizeof o, "cd && timeout 0.7 find . -maxdepth 6 -path '*/.*' -prune -o -iname '*'%s'*' -print 2>/dev/null | head -8", s);
        free(s);
        for (char *l = strtok_r(o, "\n", &ctx); l && n < max; l = strtok_r(NULL, "\n", &ctx)) {
            Hit *t = &h[n];
            snprintf(t->file, sizeof t->file, "%s/%s", home_dir(), l + 2);
            t->icon = file_icon(t->file, 0);
            t->name = strrchr(t->file, '/') + 1;
            t->what = t->file + strlen(home_dir()) + 1;
            t->cmd = NULL;
            t->app = NULL;
            n++;
        }
    }
    return n;
}

int menu_main(int argc, char **argv) {
    (void)argc; (void)argv;
    z_init();
    enum { COLS = 46, PITCH = 19, ROWN = 11 };
    int w = COLS * 8 + SHADOW, h = 32 * 8 + SHADOW, W = COLS * 8, H = 32 * 8;
    int y = zlh - 15 - h, x = 8;
    if (y < 0) y = 0;
    if (x + w > zlw) x = 0;
    Win *v = z_open("menu", "MENU", x, y, w, h, Z_POPUP | Z_FIXED);
    z_single("_ZIGGURAT_MENU");
    z_shadow_shape(v, SHADOW);
    XMapRaised(zd, v->id);
    XSync(zd, False);
    z_grab(v);
    Field f;
    field_set(&f, "");
    static Hit hits[40];
    int sel = 0, n = nzapps, cw = (W - 16) / 2;
    Ev e = { .type = EV_TICK };
    for (;;) {
        int go = -1, act = -1, was = f.s[0] != 0;
        if (e.type == EV_KEY && e.key != XK_space && field_key(&f, &e)) { sel = 0; n = f.s[0] ? search(f.s, hits, 11) : nzapps; }
        else if (e.type == EV_KEY && e.key == XK_space && was && field_key(&f, &e)) { sel = 0; n = search(f.s, hits, 11); }
        int find = f.s[0] != 0;
        zg = v;
        ui = &e;
        rect(0, 0, w, h, PIC(BLACK));
        box(0, 0, COLS, 32, "MENU", PURPLE, WHITE);
        text(12, 14, "Search:", DGRAY, CLEAR);
        field_draw(&f, 72, 11, W - 84, 1, 0);
        for (int i = 0; i < n; i++) {
            int iy = 28 + (find ? i : i % ROWN) * PITCH, ix = 8 + (find ? 0 : i / ROWN * cw), iw = find ? W - 16 : cw;
            if (e.type == EV_MOVE && over(ix, iy, iw, PITCH)) sel = i;
            if (hit(ix, iy, iw, PITCH)) go = i;
            if (i == sel) rect(ix + 1, iy, iw - 2, PITCH, HBG);
            int c = i == sel ? HFG : BLUE;
            if (find) {
                icon(ix + 6, iy + 1, hits[i].icon);
                textn(ix + 28, iy + 6, hits[i].name, 20, c, CLEAR);
                textn(ix + 196, iy + 6, hits[i].what, 19, i == sel ? HFG : DGRAY, CLEAR);
            } else {
                icon(ix + 6, iy + 1, zapps[i].icon);
                text(ix + 28, iy + 6, zapps[i].name, c, CLEAR);
            }
        }
        if (find && !n) text(16, 34, "Nothing found.", DGRAY, CLEAR);
        rect(8, H - 20, W - 16, 1, PURPLE);
        const char *tip = !n ? "" : find ? hits[sel].what : zapps[sel].what;
        textn(12, H - 15, tip, 33, PURPLE, CLEAR);
        icon(W - 74, H - 19, "lock");
        icon(W - 52, H - 19, "restart");
        icon(W - 30, H - 19, "power");
        for (int i = 0; i < 3; i++) {
            int bx = W - 76 + i * 22;
            static const char *const say[] = { "Lock the screen", "Restart", "Turn off" };
            if (over(bx, H - 20, 20, 17)) { frame(bx, H - 20, 20, 18, RED); rect(10, H - 16, 268, 10, WHITE); text(12, H - 15, say[i], RED, CLEAR); }
            if (hit(bx, H - 20, 20, 17)) act = i;
        }
        z_present(v);
        if (hit((COLS - 5) * 8, 0, 24, 8)) return 0;
        if (e.type == EV_DOWN && go < 0 && act < 0 && !over(0, 0, W, H)) return 0;
        if (e.type == EV_KEY) {
            KeySym k = e.key;
            if (k == XK_Escape || k == XK_Super_L || k == XK_Super_R) return 0;
            if (n) {
                if (k == XK_Down || k == XK_Tab) sel = (sel + 1) % n;
                if (k == XK_Up) sel = (sel + n - 1) % n;
                if (!find && (k == XK_Right || k == XK_Left)) sel = sel >= ROWN ? sel - ROWN : sel + ROWN < n ? sel + ROWN : sel;
                if (k == XK_Return || (k == XK_space && !find)) go = sel;
            }
            if (go < 0) { e.type = EV_TICK; continue; }
        }
        if (act >= 0) {
            let_go();
            launch(act == 0 ? "zigui lock" : act == 1 ? "zigui bye restart" : "zigui power");
            return 0;
        }
        if (go >= 0) {
            let_go();
            if (!find) launch(zapps[go].cmd);
            else if (hits[go].cmd) launch(hits[go].cmd);
            else if (hits[go].app) start_app(hits[go].app);
            else open_path(hits[go].file);
            return 0;
        }
        z_next(1000, &e);
    }
}

int power_main(int argc, char **argv) {
    (void)argc; (void)argv;
    z_init();
    static const struct { const char *label; int col; const char *cmd; } b[] = {
        { "Turn off", RED, "zigui bye off" }, { "Restart", BLUE, "zigui bye restart" }, { "Lock", PURPLE, "zigui lock" }, { "Go back", DGRAY, NULL } };
    enum { COLS = 44, ROWS = 11 };
    int w = COLS * 8 + SHADOW, h = ROWS * 8 + SHADOW;
    Win *v = z_open("power", "Turn off", (zlw - w) / 2, (zlh - h) / 2, w, h, Z_POPUP | Z_FIXED);
    z_single("_ZIGGURAT_POWER");
    z_shadow_shape(v, SHADOW);
    XMapRaised(zd, v->id);
    XSync(zd, False);
    z_grab(v);
    int sel = 0;
    Ev e = { .type = EV_TICK };
    for (;;) {
        int go = -1;
        zg = v;
        ui = &e;
        rect(0, 0, w, h, PIC(BLACK));
        box(0, 0, COLS, ROWS, "Turn off", RED, WHITE);
        icon_big(16, 16, "logo", 2);
        text(60, 20, "Finished for now?", BLACK, CLEAR);
        text(60, 32, "Save your work first.", DGRAY, CLEAR);
        for (int i = 0, x = 16; i < 4; i++) {
            int bw = ulen(b[i].label) * 8 + 12;
            if (e.type == EV_MOVE && over(x, 58, bw, 13)) sel = i;
            if (i == sel) frame(x - 2, 56, bw + 4, 17, RED);
            if (button(x, 58, b[i].label, WHITE, b[i].col)) go = i;
            x += bw + 10;
        }
        z_present(v);
        if (hit((COLS - 5) * 8, 0, 24, 8) || (e.type == EV_DOWN && !over(0, 0, COLS * 8, ROWS * 8))) return 0;
        if (e.type == EV_KEY) {
            if (e.key == XK_Escape) return 0;
            if (e.key == XK_Right || e.key == XK_Tab) sel = (sel + 1) % 4;
            if (e.key == XK_Left) sel = (sel + 3) % 4;
            if (e.key == XK_Return || e.key == XK_space) go = sel;
            if (go < 0) { e.type = EV_TICK; continue; }
        }
        if (go >= 0) {
            let_go();
            if (b[go].cmd) launch(b[go].cmd);
            return 0;
        }
        z_next(1000, &e);
    }
}
