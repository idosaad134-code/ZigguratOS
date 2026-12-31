/* Ziggurat Studio: write a Ziggurat Script program, press F5, watch it run. */
#include "z16.h"
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <pty.h>
#undef CTRL                                      /* the terminal headers have their own */
#define CTRL(e) (((e)->mods & ControlMask) != 0)
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

static Doc doc;
static char path[1200], note[300];
static int note_col = BLUE;
static pid_t child;
static int tty = -1, from_top;
static char **out;                              /* what the program printed, line by line */
static int nout, half;                          /* half: the last line is not finished yet */
static const char *const EX = "/usr/local/share/ziggurat/zs/examples";

static void add_out(const char *s, int n) {
    for (int i = 0; i < n; i++) {
        if (s[i] == '\r') continue;
        if (s[i] == 27) {                       /* colour codes are left out, "clear the screen" is obeyed */
            int j = i + 1;
            if (j < n && s[j] == '[') { j++; while (j < n && !isalpha((unsigned char)s[j])) j++; }
            if (j < n && s[j] == 'J') { for (int k = 0; k < nout; k++) free(out[k]); nout = half = 0; }
            i = j;
            continue;
        }
        if (!half) {
            if (nout == 3000) { free(out[0]); memmove(out, out + 1, sizeof *out * 2999); nout--; }
            if (!out) out = calloc(3001, sizeof *out);
            out[nout++] = strdup("");
            half = 1;
        }
        if (s[i] == '\n') { half = 0; continue; }
        char *l = out[nout - 1];
        size_t k = strlen(l);
        if (k > 400) { half = 0; i--; continue; }
        l = out[nout - 1] = realloc(l, k + 2);
        l[k] = s[i];
        l[k + 1] = 0;
    }
}

static void say(int c, const char *s) { snprintf(note, sizeof note, "%s", s); note_col = c; }
static const char *base(void) { const char *b = strrchr(path, '/'); return path[0] ? b ? b + 1 : path : "new program"; }

static int save(int as) {
    char p[1200];
    snprintf(p, sizeof p, "%s", path);
    if (as || !p[0] || !strncmp(p, EX, strlen(EX))) {
        const char *b = p[0] ? base() : "";
        char keep[300];
        snprintf(keep, sizeof keep, "%s", b);
        snprintf(p, sizeof p, "%s/Documents/%s", home_dir(), keep);
        if (!ask_file("Save program", p, sizeof p, 1, ".zs")) return 0;
    }
    if (!doc_save(&doc, p)) { ask("Save program", "studio", "This file can't be written here. Pick another folder.", "OK", NULL, NULL); return 0; }
    strcpy(path, p);
    say(GREEN, "Saved.");
    return 1;
}
static int may_leave(void) { int k = leave_unsaved(&doc, base()); return k == 1 || (k == 0 && save(0)); }

static void stop(void) { if (child > 0) { kill(-child, SIGKILL); } }

static void start(void) {
    char p[1300], dir[1300];
    int was = doc.dirty;
    if (child > 0) return;
    for (int k = 0; k < nout; k++) free(out[k]);
    nout = half = from_top = 0;
    doc.mark = -1;
    if (path[0] && strncmp(path, EX, strlen(EX))) { if (doc.dirty && !doc_save(&doc, path)) say(RED, "Could not save."); snprintf(p, sizeof p, "%s", path); }
    else { snprintf(p, sizeof p, "/tmp/%d-%s", (int)getuid(), path[0] ? base() : "program.zs"); doc_save(&doc, p); doc.dirty = was; }
    snprintf(dir, sizeof dir, "%s", path[0] ? path : home_dir());
    if (path[0]) *strrchr(dir, '/') = 0;
    struct winsize ws = { .ws_row = 25, .ws_col = 80 };
    child = forkpty(&tty, NULL, NULL, &ws);
    if (child == 0) {
        if (chdir(dir)) {}
        setenv("TERM", "dumb", 1);
        execlp("zs", "zs", p, (char *)NULL);
        _exit(127);
    }
    fcntl(tty, F_SETFL, O_NONBLOCK);
    fcntl(tty, F_SETFD, FD_CLOEXEC);
    say(PURPLE, "Running ...");
}

static void listen_(void) {
    char b[8192];
    ssize_t k;
    int st, end = 0;
    if (child <= 0) return;
    if (waitpid(child, &st, WNOHANG) == child) end = 1;
    for (int i = 0; i < 40 && (k = read(tty, b, sizeof b)) > 0; i++) add_out(b, k);
    if (!end) return;
    close(tty);
    tty = -1;
    child = 0;
    say(GREEN, WIFSIGNALED(st) ? "Stopped." : "Finished.");
    if (!WIFEXITED(st) || WEXITSTATUS(st) == 0) return;
    for (int i = nout - 1; i >= 0 && i > nout - 6; i--) {               /* name.zs:12: what is wrong */
        const char *c = strstr(out[i], ".zs:");
        if (!c || !isdigit((unsigned char)c[4])) continue;
        int line = atoi(c + 4);
        char m[300];
        snprintf(m, sizeof m, "Line %d: %s", line, strchr(c + 4, ':') + 2);
        say(RED, m);
        doc_goto(&doc, line - 1, 0);
        doc.mark = line - 1;
    }
}

static void put_in_menu(void) {
    char name[120] = "", file[1300], d[900], c[1500];
    if (!path[0] || !strncmp(path, EX, strlen(EX))) { if (!save(1)) return; }
    if (doc.dirty && !save(0)) return;
    snprintf(name, sizeof name, "%.*s", (int)strcspn(base(), "."), base());
    if (!ask_text("Make it an app", "Name in the menu:", name, sizeof name, 0) || !name[0]) return;
    snprintf(c, sizeof c, "mkdir -p '%s/.local/share/applications'", home_dir());
    if (system(c)) {}
    snprintf(d, sizeof d, "%s/.local/share/applications/zs-", home_dir());
    for (char *p = name, *q = d + strlen(d); *p && q < d + sizeof d - 20; p++) { *q++ = isalnum((unsigned char)*p) ? *p : '-'; *q = 0; }
    strcat(d, ".desktop");
    FILE *f = fopen(d, "w");
    char *q = quote(path);
    if (f) { fprintf(f, "[Desktop Entry]\nType=Application\nName=%s\nExec=zs %s\nX-Ziggurat-Icon=studio\n", name, q); fclose(f); }
    free(q);
    snprintf(file, sizeof file, "%s is in the MENU now: type its name there, or look in All programs.", name);
    ask("Make it an app", "studio", file, "OK", NULL, NULL);
}

static void help(void) {
    Win *v = z_open("zshelp", "All functions", -1, -1, 400, 280, Z_DIALOG);
    z_icon(v, "studio");
    XMapRaised(zd, v->id);
    Field f;
    int off = 0, sel = 0;
    field_set(&f, "");
    Ev e = { .type = EV_TICK };
    for (;;) {
        int n = 0, rows = (v->h - 34) / 11, y = 24, pick = -1;
        zg = v;
        ui = &e;
        if (e.type == EV_KEY && field_key(&f, &e)) off = sel = 0;
        if (e.type == EV_KEY && e.key == XK_Down) sel++;
        if (e.type == EV_KEY && e.key == XK_Up) sel--;
        if (e.type == EV_WHEEL) off -= e.button * 3;
        rect(0, 0, v->w, v->h, WHITE);
        text(8, 7, "Find:", DGRAY, CLEAR);
        field_draw(&f, 52, 4, v->w - 60, 1, 0);
        const char *s;
        for (int i = 0; (s = zs_function(i)); i++) if (!f.s[0] || strcasestr(s, f.s)) n++;
        if (sel >= n) sel = n - 1;
        if (sel < 0) sel = 0;
        if (e.type == EV_KEY) { if (sel < off) off = sel; if (sel >= off + rows) off = sel - rows + 1; }
        int t = vscroll(v->w - 10, 22, rows * 11, n, rows, &off), k = 0;
        (void)t;
        for (int i = 0; (s = zs_function(i)); i++) {
            if (f.s[0] && !strcasestr(s, f.s)) continue;
            if (k >= off && k < off + rows) {
                int hot = over(4, y, v->w - 18, 11);
                if (hot && e.type == EV_MOVE) sel = k;
                if (k == sel) rect(4, y, v->w - 18, 11, HBG);
                textn(8, y + 2, s, (v->w - 30) / 8, k == sel ? HFG : BLUE, CLEAR);
                if (hit(4, y, v->w - 18, 11) || (k == sel && e.type == EV_KEY && e.key == XK_Return)) pick = i;
                y += 11;
            }
            k++;
        }
        text(8, v->h - 10, "Click one to put it in your program.", DGRAY, CLEAR);
        z_present(v);
        if (pick >= 0) { char w[60]; s = zs_function(pick); snprintf(w, sizeof w, "%.*s(", (int)strcspn(s, "("), s); doc_insert(&doc, w); break; }
        if ((e.type == EV_CLOSE && e.win == v) || (e.type == EV_KEY && e.key == XK_Escape)) break;
        z_next(1000, &e);
    }
    z_close(v);
}

int studio_main(int argc, char **argv) {
    doc_new(&doc);
    doc.numbers = 1;
    doc.paint = zs_paint;
    if (argc > 1) {
        if (argv[1][0] == '/') snprintf(path, sizeof path, "%s", argv[1]);
        else { char c[600]; snprintf(path, sizeof path, "%s/%s", getcwd(c, sizeof c) ? c : "", argv[1]); }
        doc_load(&doc, path);
    } else doc_set(&doc, "// Press F5 to run this program.\nPRINT \"Hello from Uruk!\";\n\nFOR i = 1 TO 3 {\n    PRINT \"Step\", i;\n}\n");
    Win *v = z_app("studio", "Ziggurat Studio", "studio", 470, 380, 0);
    Field in;
    field_set(&in, "");
    int typing = 0, split = 30;
    char was[500] = "", t[500];
    Ev e = { .type = EV_TICK };
    for (;;) {
        listen_();
        int W = v->w, H = v->h, act = 0, x = 4, run = child > 0, low = H * split / 100, top = 19, bottom = H - low - 13;
        zg = v;
        ui = &e;
        if (e.type == EV_KEY) {
            KeySym k = e.key;
            if (k == XK_F5) act = run ? 2 : 1;
            else if (k == XK_Escape && run) act = 2;
            else if (k == XK_F1) act = 7;
            else if (CTRL(&e)) act = k == XK_s ? SHIFT(&e) ? 9 : 3 : k == XK_o ? 4 : k == XK_n ? 5 : k == XK_q || k == XK_w ? 10 : k == XK_f ? 11 : k == XK_r ? 1 : 0;
            else if (typing && run) {
                if (k == XK_Return) { char b[700]; int m = snprintf(b, sizeof b, "%s\n", in.s); if (write(tty, b, m) < 0) {} field_set(&in, ""); } else field_key(&in, &e);
                e.type = EV_TICK;
            }
        }
        if (e.type == EV_DOWN) typing = run && e.y > bottom + 12;
        if (!run) typing = 0;
        if (!act) doc_event(&doc, &e, 4, top, W - 6, bottom - top);
        zg = v;
        rect(0, 0, W, H, WHITE);
        doc_draw(&doc, 4, top, W - 6, bottom - top, !typing);
        rect(0, 0, W, 18, WHITE);
        if (tool(&x, 2, run ? "Stop F5" : "Run F5", run ? RED : GREEN)) act = run ? 2 : 1;
        if (tool(&x, 2, "New", PURPLE)) act = 5;
        if (tool(&x, 2, "Open", BLUE)) act = 4;
        if (tool(&x, 2, "Save", BLUE)) act = 3;
        if (tool(&x, 2, "Examples", PURPLE)) act = 6;
        if (tool(&x, 2, "Functions", CYAN)) act = 7;
        if (tool(&x, 2, "Make app", DGRAY)) act = 8;
        rect(0, 17, W, 1, BLUE);
        /* the word under the cursor explains itself */
        char w[40] = "";
        const char *l = doc.ln[doc.cy];
        int a = doc.cx, b = doc.cx;
        while (a > 0 && isalnum((unsigned char)l[a - 1])) a--;
        while (isalnum((unsigned char)l[b])) b++;
        if (b == a && a > 0 && l[a - 1] == '(') { b = --a; while (a > 0 && isalnum((unsigned char)l[a - 1])) a--; }
        snprintf(w, sizeof w, "%.*s", b - a > 39 ? 39 : b - a, l + a);
        const char *use = w[0] ? zs_usage(w) : NULL;
        rect(0, bottom, W, 13, BLUE);
        textn(6, bottom + 3, doc.mark >= 0 || run || !use ? note : use, (W - 90) / 8, note_col == RED && (doc.mark >= 0) ? HBG : WHITE, CLEAR);
        char pos[30];
        snprintf(pos, sizeof pos, "%d:%d", doc.cy + 1, doc.cx + 1);
        text_right(W - 6, bottom + 3, pos, WHITE);
        if (over(0, bottom, W, 13) && e.type == EV_WHEEL) split += e.button * 5, split = split < 12 ? 12 : split > 70 ? 70 : split;
        int oy = bottom + 13, rows = (H - oy - 4 - (run ? 15 : 0)) / 10;
        rect(0, oy, W, H - oy, PIC(BLACK));
        if (e.type == EV_WHEEL && over(0, oy, W, H - oy)) from_top += e.button * 3;
        if (from_top > nout - rows) from_top = nout - rows;
        if (from_top < 0) from_top = 0;
        for (int i = 0; i < rows; i++) { int k = (nout > rows ? nout - rows - from_top : 0) + i; if (k >= 0 && k < nout) textn(6, oy + 4 + i * 10, out[k], (W - 10) / 8, strstr(out[k], ".zs:") ? PIC(LRED) : PIC(LGREEN), CLEAR); }
        if (run) { text(6, H - 12, "Answer:", PIC(LGRAY), CLEAR); field_draw(&in, 68, H - 16, W - 74, typing, 0); }
        else if (!nout) text(6, oy + 4, "What your program prints shows up here.", PIC(DGRAY), CLEAR);
        z_present(v);
        snprintf(t, sizeof t, "Ziggurat Studio  %s%s", base(), doc.dirty ? " *" : "");
        if (strcmp(t, was)) { z_title(v, t); strcpy(was, t); }

        if (e.type == EV_CLOSE) act = 10;
        ui = NULL;
        if (act == 1) { start(); typing = 0; }
        if (act == 2) stop();
        if (act == 3 || act == 9) save(act == 9);
        if (act == 4 && may_leave()) {
            char p[1200];
            snprintf(p, sizeof p, "%s/Documents", home_dir());
            if (path[0] && strncmp(path, EX, strlen(EX))) { snprintf(p, sizeof p, "%s", path); *strrchr(p, '/') = 0; }
            if (ask_file("Open program", p, sizeof p, 0, ".zs") && doc_load(&doc, p)) { strcpy(path, p); note[0] = 0; }
        }
        if (act == 5 && may_leave()) { doc_set(&doc, ""); path[0] = note[0] = 0; }
        if (act == 6 && may_leave()) {
            static char names[30][60];
            Item m[31] = { 0 };
            struct dirent **d;
            int n = scandir(EX, &d, NULL, alphasort), k = 0;
            for (int i = 0; i < n; i++) { if (strstr(d[i]->d_name, ".zs") && k < 30) { snprintf(names[k], 60, "%s", d[i]->d_name); m[k].label = names[k]; k++; } free(d[i]); }
            if (n >= 0) free(d);
            k = popup_here(m);
            if (k >= 0) { snprintf(path, sizeof path, "%s/%s", EX, names[k]); doc_load(&doc, path); note[0] = 0; }
        }
        if (act == 7) help();
        if (act == 8) put_in_menu();
        if (act == 10 && may_leave()) { stop(); return 0; }
        if (act == 11) { char f[200] = ""; if (ask_text("Find", "Text:", f, sizeof f, 0) && !doc_find(&doc, f, 0)) say(RED, "Not found."); }
        if (act) { e.type = EV_TICK; continue; }
        z_next(child > 0 ? 60 : 1000, &e);
    }
}
