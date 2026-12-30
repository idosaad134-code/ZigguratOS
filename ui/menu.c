/* The MENU, the list of extra programs, and the "Turn off" box. */
#include "z16.h"
#include <ctype.h>
#include <dirent.h>
#include <unistd.h>

typedef struct { const char *icon, *name; KeySym key; const char *kname; int col; const char *cmd; } Item;
static const Item items[] = {
    { "web", "Firefox", XK_F1, "F1", BLUE, "web" },
    { "files", "Files", XK_F2, "F2", BROWN, "files" },
    { "terminal", "Terminal", XK_F3, "F3", BLACK, "terminal" },
    { "editor", "Text editor", XK_F4, "F4", PURPLE, "edit" },
    { "calc", "Calculator", XK_F5, "F5", DGRAY, "zigui calc" },
    { "snake", "Snake", XK_F6, "F6", GREEN, "zigui snake" },
    { "wifi", "WiFi", XK_F7, "F7", LBLUE, "zigui wifi" },
    { "sound", "Sound", XK_F8, "F8", LPURPLE, "zigui sound" },
    { "more", "More programs", XK_F9, "F9", CYAN, "zigui apps" },
    { "power", "Turn off", XK_F10, "F10", RED, "zigui power" },
};
enum { NITEMS = sizeof items / sizeof *items, SHADOW = 5 };

/* Only one popup at a time: opening it again closes it. */
static void single(const char *name) {
    Atom a = XInternAtom(zd, name, False);
    Window o = XGetSelectionOwner(zd, a);
    if (o) { XKillClient(zd, o); XSync(zd, False); exit(0); }
    XSetSelectionOwner(zd, a, zg->id, CurrentTime);
}

static void grab_all(Win *w) {
    for (int i = 0; i < 60; i++) {
        int k = XGrabKeyboard(zd, w->id, False, GrabModeAsync, GrabModeAsync, CurrentTime);
        int p = XGrabPointer(zd, w->id, True, ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
                             GrabModeAsync, GrabModeAsync, None, None, CurrentTime);
        if (k == GrabSuccess && p == GrabSuccess) return;
        usleep(20000);
    }
}

int menu_main(int argc, char **argv) {
    (void)argc; (void)argv;
    z_init();
    enum { COLS = 26, ROWS = 33, PITCH = 24 };
    int w = COLS * 8 + SHADOW, h = ROWS * 8 + SHADOW;
    int y = zlh - 15 - h;
    if (y < 0) y = 0;
    Win *v = z_open("menu", "MENU", 8, y, w, h, Z_POPUP | Z_FIXED);
    single("_ZIGGURAT_MENU");
    z_shadow_shape(v, SHADOW);
    XMapRaised(zd, v->id);
    XSync(zd, False);
    grab_all(v);
    int sel = 0;
    Ev e = { .type = EV_TICK };
    for (;;) {
        int go = -1;
        ui = &e;
        rect(0, 0, w, h, BLACK);
        box(0, 0, COLS, ROWS, "MENU", PURPLE, WHITE);
        for (int i = 0; i < NITEMS; i++) {
            int iy = 13 + i * PITCH;
            if (e.type == EV_MOVE && over(8, iy - 3, COLS * 8 - 16, PITCH - 1)) sel = i;
            if (hit(8, iy - 3, COLS * 8 - 16, PITCH - 1)) go = i;
            if (i == sel) rect(9, iy - 3, COLS * 8 - 18, 22, YELLOW);
            icon(16, iy, items[i].icon);
            text(42, iy + 4, items[i].name, items[i].col, CLEAR);
            text(COLS * 8 - 10 - ulen(items[i].kname) * 8, iy + 4, items[i].kname, DGRAY, CLEAR);
        }
        z_present(v);
        if (hit((COLS - 5) * 8, 0, 24, 8)) return 0;
        if (e.type == EV_DOWN && go < 0 && !over(0, 0, COLS * 8, ROWS * 8)) return 0;
        if (e.type == EV_KEY) {
            KeySym k = e.key;
            if (k == XK_Escape || k == XK_Super_L || k == XK_Super_R) return 0;
            if (k == XK_Down || k == XK_Tab) sel = (sel + 1) % NITEMS;
            if (k == XK_Up) sel = (sel + NITEMS - 1) % NITEMS;
            if (k == XK_Return || k == XK_space) go = sel;
            for (int i = 0; i < NITEMS; i++) if (k == items[i].key) go = i;
            if (isalpha(e.ch))
                for (int i = 1; i <= NITEMS; i++) {
                    int j = (sel + i) % NITEMS;
                    if (tolower(items[j].name[0]) == tolower(e.ch)) { sel = j; break; }
                }
            if (go < 0) { e.type = EV_TICK; continue; }
        }
        if (go >= 0) {
            XUngrabKeyboard(zd, CurrentTime);
            XUngrabPointer(zd, CurrentTime);
            XSync(zd, False);
            launch(items[go].cmd);
            return 0;
        }
        z_next(1000, &e);
    }
}

/* ---------------------------------------------- More programs */
typedef struct { char name[80], exec[300]; int term; } App;
static App apps[400];
static int napps;

static void read_desktop(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f || napps >= 400) { if (f) fclose(f); return; }
    App a = { "", "", 0 };
    char l[1024];
    int main_part = 0, hide = 0, app = 0;
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0;
        if (l[0] == '[') { main_part = !strcmp(l, "[Desktop Entry]"); continue; }
        if (!main_part) continue;
        if (!strncmp(l, "Name=", 5)) snprintf(a.name, sizeof a.name, "%s", l + 5);
        else if (!strncmp(l, "Exec=", 5)) snprintf(a.exec, sizeof a.exec, "%s", l + 5);
        else if (!strcmp(l, "Terminal=true")) a.term = 1;
        else if (!strcmp(l, "Type=Application")) app = 1;
        else if (!strcmp(l, "NoDisplay=true") || !strcmp(l, "Hidden=true") || !strncmp(l, "OnlyShowIn=", 11)) hide = 1;
    }
    fclose(f);
    if (hide || !app || !a.name[0] || !a.exec[0]) return;
    char *o = a.exec;
    for (char *p = a.exec; *p; p++) {                      /* drop %f %U and friends */
        if (*p == '%' && p[1]) { p++; if (*p == '%') *o++ = '%'; continue; }
        *o++ = *p;
    }
    *o = 0;
    for (int i = 0; i < napps; i++) if (!strcmp(apps[i].name, a.name)) return;
    apps[napps++] = a;
}

static int by_name(const void *a, const void *b) { return strcasecmp(((App *)a)->name, ((App *)b)->name); }

int apps_main(int argc, char **argv) {
    (void)argc; (void)argv;
    char dir[3][300], p[700];
    snprintf(dir[0], 300, "%s/.local/share/applications", getenv("HOME") ? getenv("HOME") : "");
    strcpy(dir[1], "/usr/local/share/applications");
    strcpy(dir[2], "/usr/share/applications");
    for (int i = 0; i < 3; i++) {
        DIR *d = opendir(dir[i]);
        struct dirent *e;
        while (d && (e = readdir(d)))
            if (strstr(e->d_name, ".desktop")) { snprintf(p, sizeof p, "%s/%s", dir[i], e->d_name); read_desktop(p); }
        if (d) closedir(d);
    }
    qsort(apps, napps, sizeof *apps, by_name);
    z_init();
    enum { W = 288, H = 236, LINES = 15 };
    Win *v = z_open("apps", "More programs", -1, -1, W, H, Z_FIXED);
    z_icon(v, "more");
    XMapWindow(zd, v->id);
    char find[40] = "";
    int sel = 0, off = 0;
    Ev e = { .type = EV_TICK };
    for (;;) {
        int list[400], n = 0, go = 0;
        for (int i = 0; i < napps; i++) if (!find[0] || strcasestr(apps[i].name, find)) list[n++] = i;
        if (sel >= n) sel = n ? n - 1 : 0;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        text(8, 7, "Find:", DGRAY, CLEAR);
        frame(52, 4, W - 60, 14, BLUE);
        int cx = text(57, 7, find, BLACK, CLEAR);
        rect(cx, 7, 8, 8, BLUE);
        if (e.type == EV_WHEEL) off -= e.button * 3;
        if (e.type == EV_KEY) { if (sel < off) off = sel; if (sel >= off + LINES) off = sel - LINES + 1; }
        if (off > n - LINES) off = n - LINES;
        if (off < 0) off = 0;
        for (int i = 0; i < LINES && off + i < n; i++) {
            int y = 24 + i * 13, k = off + i;
            if (e.type == EV_MOVE && over(4, y, W - 16, 13)) sel = k;
            if (hit(4, y, W - 16, 13)) { sel = k; go = 1; }
            if (k == sel) rect(4, y, W - 16, 13, YELLOW);
            textn(10, y + 3, apps[list[k]].name, (W - 30) / 8, k == sel ? RED : BLUE, CLEAR);
        }
        if (!n) text(10, 28, "Nothing with that name.", DGRAY, CLEAR);
        if (n > LINES) {
            int th = LINES * 13, k = th * LINES / n;
            for (int yy = 0; yy < th; yy += 8) text(W - 10, 24 + yy, "░", LGRAY, CLEAR);
            rect(W - 10, 24 + (th - k) * off / (n - LINES), 8, k, BLUE);
        }
        text(8, H - 10, "sudo apt install <name> adds more", DGRAY, CLEAR);
        z_present(v);
        if (e.type == EV_CLOSE) return 0;
        if (e.type == EV_KEY) {
            int l = strlen(find);
            if (e.key == XK_Escape) return 0;
            else if (e.key == XK_Down) sel += sel < n - 1;
            else if (e.key == XK_Up) sel -= sel > 0;
            else if (e.key == XK_Next) sel = sel + LINES < n ? sel + LINES : n - 1;
            else if (e.key == XK_Prior) sel = sel > LINES ? sel - LINES : 0;
            else if (e.key == XK_Return) go = n > 0;
            else if (e.key == XK_BackSpace && l) { find[l - 1] = 0; sel = 0; }
            else if (e.ch && l < 25) { find[l] = e.ch; find[l + 1] = 0; sel = 0; }
            if (!go) {                                      /* draw again with the new choice */
                if (sel < off) off = sel;
                if (sel >= off + LINES) off = sel - LINES + 1;
                e.type = EV_TICK;
                continue;
            }
        }
        if (go && n) {
            char cmd[420];
            snprintf(cmd, sizeof cmd, apps[list[sel]].term ? "zterm -e %s" : "%s", apps[list[sel]].exec);
            launch(cmd);
            return 0;
        }
        z_next(1000, &e);
    }
}

/* ---------------------------------------------- Turn off */
int power_main(int argc, char **argv) {
    (void)argc; (void)argv;
    z_init();
    static const struct { const char *label; int col; const char *cmd; } b[] = {
        { "Turn off", RED, "systemctl poweroff" }, { "Restart", BLUE, "systemctl reboot" }, { "Go back", DGRAY, NULL } };
    enum { COLS = 34, ROWS = 11 };
    int w = COLS * 8 + SHADOW, h = ROWS * 8 + SHADOW;
    Win *v = z_open("power", "Turn off", (zlw - w) / 2, (zlh - h) / 2, w, h, Z_POPUP | Z_FIXED);
    single("_ZIGGURAT_POWER");
    z_shadow_shape(v, SHADOW);
    XMapRaised(zd, v->id);
    XSync(zd, False);
    grab_all(v);
    int sel = 0;
    Ev e = { .type = EV_TICK };
    for (;;) {
        int go = -1;
        ui = &e;
        rect(0, 0, w, h, BLACK);
        box(0, 0, COLS, ROWS, "Turn off", RED, WHITE);
        icon(20, 20, "power");
        text(48, 20, "Finished for now?", BLACK, CLEAR);
        text(48, 32, "Save your work first.", DGRAY, CLEAR);
        for (int i = 0, x = 20; i < 3; i++) {
            int bw = ulen(b[i].label) * 8 + 12;
            if (e.type == EV_MOVE && over(x, 56, bw, 13)) sel = i;
            if (i == sel) { frame(x - 2, 54, bw + 4, 17, BLACK); frame(x - 1, 55, bw + 2, 15, YELLOW); }
            if (button(x, 56, b[i].label, WHITE, b[i].col)) go = i;
            x += bw + 12;
        }
        z_present(v);
        if (hit((COLS - 5) * 8, 0, 24, 8) || (e.type == EV_DOWN && !over(0, 0, COLS * 8, ROWS * 8))) return 0;
        if (e.type == EV_KEY) {
            if (e.key == XK_Escape) return 0;
            if (e.key == XK_Right || e.key == XK_Tab) sel = (sel + 1) % 3;
            if (e.key == XK_Left) sel = (sel + 2) % 3;
            if (e.key == XK_Return || e.key == XK_space) go = sel;
            if (go < 0) { e.type = EV_TICK; continue; }
        }
        if (go >= 0) {
            if (b[go].cmd) launch(b[go].cmd);
            return 0;
        }
        z_next(1000, &e);
    }
}
