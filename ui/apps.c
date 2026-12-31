/* The apps that come with the system, and the list of everything else that is installed. */
#include "z16.h"
#include <dirent.h>

const AppInfo zapps[] = {
    { "web", "web", "Firefox", "Browse the web", "web" },
    { "scribe", "scribe", "Scribe", "Your files and folders", "zigui scribe" },
    { "nisaba", "nisaba", "Nisaba", "Write and edit text", "zigui nisaba" },
    { "shell", "shell", "Ziggurat Shell", "The terminal: type commands", "terminal" },
    { "pigment", "pigment", "Pigment", "Paint in 16 colours", "zigui pigment" },
    { "seer", "seer", "Seer", "Look at pictures", "zigui seer" },
    { "lyre", "lyre", "Lyre", "Play music", "zigui lyre" },
    { "utu", "utu", "Utu", "Clock, calendar, stopwatch, timer", "zigui utu" },
    { "abacus", "abacus", "Abacus", "Calculator", "zigui calc" },
    { "seal", "seal", "Seal", "Open and make ZIP and TAR files", "zigui seal" },
    { "studio", "studio", "Ziggurat Studio", "Write your own programs", "zigui studio" },
    { "ur", "game", "Ur Maker", "Make your own games", "zigui ur" },
    { "snake", "snake", "Snake", "Eat apples, don't crash", "zigui snake" },
    { "market", "market", "Tablet Market", "Get more apps and games", "zigui market" },
    { "caravan", "caravan", "Caravan", "Send files to PCs near you", "zigui caravan" },
    { "ark", "ark", "Ark", "Back up your files", "zigui ark" },
    { "watch", "watchtower", "Watchtower", "What the PC is doing, logs, disks", "zigui watch" },
    { "wifi", "wifi", "WiFi", "Connect to a network", "zigui wifi" },
    { "sound", "sound", "Sound", "Speakers, microphone, volume", "zigui sound" },
    { "control", "control", "Temple Control", "All settings", "zigui control" },
    { "enki", "enki", "Enki", "About this PC", "zigui enki" },
    { "more", "more", "All programs", "Everything that is installed", "zigui apps" },
};
const int nzapps = sizeof zapps / sizeof *zapps;

static App apps[600];
static int napps;

static void read_desktop(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f || napps >= 600) { if (f) fclose(f); return; }
    App a = { "", "", "", 0 };
    char l[1024];
    int main_part = 0, hide = 0, app = 0;
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0;
        if (l[0] == '[') { main_part = !strcmp(l, "[Desktop Entry]"); continue; }
        if (!main_part) continue;
        if (!strncmp(l, "Name=", 5)) snprintf(a.name, sizeof a.name, "%s", l + 5);
        else if (!strncmp(l, "Exec=", 5)) snprintf(a.exec, sizeof a.exec, "%s", l + 5);
        else if (!strncmp(l, "X-Ziggurat-Icon=", 16)) snprintf(a.icon, sizeof a.icon, "%s", l + 16);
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

int read_apps(App **list) {
    char dir[3][300], p[700];
    snprintf(dir[0], 300, "%s/.local/share/applications", home_dir());
    strcpy(dir[1], "/usr/local/share/applications");
    strcpy(dir[2], "/usr/share/applications");
    napps = 0;
    for (int i = 0; i < 3; i++) {
        DIR *d = opendir(dir[i]);
        struct dirent *e;
        while (d && (e = readdir(d)))
            if (strstr(e->d_name, ".desktop")) { snprintf(p, sizeof p, "%s/%s", dir[i], e->d_name); read_desktop(p); }
        if (d) closedir(d);
    }
    qsort(apps, napps, sizeof *apps, by_name);
    *list = apps;
    return napps;
}

void start_app(const App *a) {
    char cmd[420];
    snprintf(cmd, sizeof cmd, a->term ? "zterm -e %s" : "%s", a->exec);
    launch(cmd);
}

int apps_main(int argc, char **argv) {
    (void)argc; (void)argv;
    App *all;
    int total = read_apps(&all);
    for (int i = 0; i < nzapps - 1 && total < 600; i++) {       /* ours too, so that this really is everything */
        App a = { "", "", "", 0 };
        snprintf(a.name, sizeof a.name, "%s", zapps[i].name);
        snprintf(a.exec, sizeof a.exec, "%s", zapps[i].cmd);
        snprintf(a.icon, sizeof a.icon, "%s", zapps[i].icon);
        int k = 0;
        while (k < total && strcmp(all[k].name, a.name)) k++;
        if (k == total) all[total++] = a;
    }
    qsort(all, total, sizeof *all, by_name);
    enum { W = 300, H = 256, LINES = 12, RH = 18 };
    Win *v = z_app("apps", "All programs", "more", W, H, Z_FIXED);
    Field find;
    field_set(&find, "");
    int sel = 0, off = 0;
    Ev e = { .type = EV_TICK };
    for (;;) {
        int list[600], n = 0, go = 0, moved = 0;
        if (e.type == EV_KEY && field_key(&find, &e)) sel = 0;
        for (int i = 0; i < total; i++) if (!find.s[0] || strcasestr(all[i].name, find.s)) list[n++] = i;
        if (e.type == EV_KEY) {
            moved = 1;
            if (e.key == XK_Escape) return 0;
            else if (e.key == XK_Down) sel++;
            else if (e.key == XK_Up) sel--;
            else if (e.key == XK_Next) sel += LINES;
            else if (e.key == XK_Prior) sel -= LINES;
            else if (e.key == XK_Return) go = n > 0;
        }
        if (sel >= n) sel = n - 1;
        if (sel < 0) sel = 0;
        if (e.type == EV_WHEEL) off -= e.button * 3;
        if (moved && sel < off) off = sel;
        if (moved && sel >= off + LINES) off = sel - LINES + 1;
        zg = v;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        text(8, 7, "Find:", DGRAY, CLEAR);
        field_draw(&find, 52, 4, W - 60, 1, 0);
        for (int i = 0; i < LINES && off + i < n; i++) {
            int y = 24 + i * RH, k = off + i;
            const App *a = &all[list[k]];
            if (e.type == EV_MOVE && over(4, y, W - 18, RH)) sel = k;
            if (hit(4, y, W - 18, RH)) { sel = k; go = 1; }
            if (k == sel) rect(4, y, W - 18, RH, HBG);
            icon(8, y + 1, a->icon[0] ? a->icon : "tablet");
            textn(30, y + 5, a->name, (W - 50) / 8, k == sel ? HFG : BLUE, CLEAR);
        }
        if (!n) text(10, 28, "Nothing with that name.", DGRAY, CLEAR);
        vscroll(W - 11, 24, LINES * RH, n, LINES, &off);
        text(8, H - 11, "More: Tablet Market", DGRAY, CLEAR);
        z_present(v);
        if (e.type == EV_CLOSE) return 0;
        if (go && n) { start_app(&all[list[sel]]); return 0; }
        z_next(1000, &e);
    }
}
