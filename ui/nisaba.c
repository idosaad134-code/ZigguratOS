/* Nisaba: write and edit text. (Nisaba was the goddess of writing.) */
#include "z16.h"
#include <ctype.h>
#include <unistd.h>

static Doc doc;
static char path[1200], say_[200];
static long say_until;

static void say(const char *s) { snprintf(say_, sizeof say_, "%s", s); say_until = z_ms() + 4000; }
static const char *base(void) { const char *b = strrchr(path, '/'); return path[0] ? b ? b + 1 : path : "New text"; }

static void look(void) { doc.paint = has_ext(path, ".zs.") ? zs_paint : NULL; if (doc.paint) doc.numbers = 1; }

static int save(int as) {
    char p[1200];
    snprintf(p, sizeof p, "%s", path);
    if (as || !p[0]) {
        if (!p[0]) snprintf(p, sizeof p, "%s/Documents/", home_dir());
        if (!ask_file("Save text", p, sizeof p, 1, "")) return 0;
        const char *b = strrchr(p, '/');
        if (b && !strchr(b, '.') && strlen(p) < sizeof p - 5) strcat(p, ".txt");
    }
    if (!doc_save(&doc, p)) { ask("Save text", "nisaba", "This file can't be written here. Pick another folder.", "OK", NULL, NULL); return 0; }
    strcpy(path, p);
    look();
    say("Saved.");
    return 1;
}

static int may_leave(void) { int k = leave_unsaved(&doc, base()); return k == 1 || (k == 0 && save(0)); }

int nisaba_main(int argc, char **argv) {
    doc_new(&doc);
    doc.wrap = conf_int("text-wrap", 1);
    doc.numbers = conf_int("text-numbers", 0);
    if (argc > 1 && argv[1][0]) {
        if (argv[1][0] == '/') snprintf(path, sizeof path, "%s", argv[1]);
        else { char c[600]; snprintf(path, sizeof path, "%s/%s", getcwd(c, sizeof c) ? c : "", argv[1]); }
        if (!access(path, F_OK) && !doc_load(&doc, path)) { z_init(); ask("Nisaba", "nisaba", "This file can't be opened.", "OK", NULL, NULL); return 1; }
        look();
    }
    Win *v = z_app("nisaba", "Nisaba", "nisaba", 440, 300, 0);
    char title[400], was[400] = "";
    Field find;
    int finding = 0;
    field_set(&find, "");
    Ev e = { .type = EV_TICK };
    for (;;) {
        int W = v->w, H = v->h, x = 4, act = 0;
        zg = v;
        ui = &e;
        if (e.type == EV_KEY && CTRL(&e)) {
            KeySym k = e.key;
            act = k == XK_n ? 1 : k == XK_o ? 2 : k == XK_s ? SHIFT(&e) ? 4 : 3 : k == XK_f ? 5 : k == XK_q || k == XK_w ? 9 : k == XK_g ? 6 : 0;
        } else if (e.type == EV_KEY && e.key == XK_F3) act = 6;
        else if (e.type == EV_KEY && finding) {
            if (e.key == XK_Escape) finding = 0;
            else if (e.key == XK_Return) act = SHIFT(&e) ? 7 : 6;
            else if (field_key(&find, &e)) { doc_goto(&doc, doc.ay, doc.ax); if (find.s[0] && !doc_find(&doc, find.s, 0)) say("Not found."); }
            e.type = EV_TICK;
        }
        int top = 19, bottom = H - 14 - (finding ? 18 : 0);
        if (!act) doc_event(&doc, &e, 4, top, W - 6, bottom - top);
        zg = v;
        rect(0, 0, W, H, WHITE);
        doc_draw(&doc, 4, top, W - 6, bottom - top, !finding);
        rect(0, 0, W, 18, WHITE);
        if (tool(&x, 2, "New", PURPLE)) act = 1;
        if (tool(&x, 2, "Open", BLUE)) act = 2;
        if (tool(&x, 2, "Save", GREEN)) act = 3;
        if (tool(&x, 2, "Save as", GREEN)) act = 4;
        if (tool(&x, 2, "Find", CYAN)) act = 5;
        if (tool(&x, 2, doc.wrap ? "Long lines" : "Wrap lines", DGRAY)) act = 10;
        if (tool(&x, 2, "1 2 3", DGRAY)) act = 11;
        rect(0, 17, W, 1, BLUE);
        if (finding) {
            int y = bottom + 1, fx = 4;
            rect(0, y, W, 17, WHITE);
            rect(0, y, W, 1, BLUE);
            text(6, y + 6, "Find:", DGRAY, CLEAR);
            field_draw(&find, 50, y + 3, W - 50 - 130, 1, 0);
            fx = W - 126;
            if (tool(&fx, y + 3, "Next", BLUE)) act = 6;
            if (tool(&fx, y + 3, "Back", BLUE)) act = 7;
            if (tool(&fx, y + 3, "X", RED)) { finding = 0; e.type = EV_TICK; continue; }
        }
        rect(0, H - 13, W, 13, BLUE);
        int words = 0;
        for (int i = 0; i < doc.n; i++) for (const char *p = doc.ln[i]; *p; p++) words += !isspace((unsigned char)*p) && (p == doc.ln[i] || isspace((unsigned char)p[-1]));
        if (say_until > z_ms()) text(6, H - 10, say_, WHITE, CLEAR);
        else textf(6, H - 10, WHITE, "Line %d of %d   %d word%s", doc.cy + 1, doc.n, words, words == 1 ? "" : "s");
        text_right(W - 6, H - 10, doc.dirty ? "not saved" : path[0] ? "saved" : "", WHITE);
        z_present(v);
        snprintf(title, sizeof title, "Nisaba  %s%s", base(), doc.dirty ? " *" : "");
        if (strcmp(title, was)) { z_title(v, title); strcpy(was, title); }

        if (e.type == EV_CLOSE) act = 9;
        if (e.type == EV_DOWN && e.button == 3 && e.y > top && e.y < bottom) {
            static const Item m[] = { { .label = "Cut", .key = "Ctrl+X" }, { .label = "Copy", .key = "Ctrl+C" }, { .label = "Paste", .key = "Ctrl+V" }, { .label = "-" }, { .label = "Undo", .key = "Ctrl+Z" }, { .label = "Redo", .key = "Ctrl+Y" },
                { .label = "Choose all", .key = "Ctrl+A" }, { .label = "-" }, { .label = "Put in the date" }, { NULL } };
            static const KeySym k[] = { XK_x, XK_c, XK_v, 0, XK_z, XK_y, XK_a };
            int c = popup_here(m);
            if (c == 8) { char o[100]; sh_out(o, sizeof o, "date '+%%A %%d %%B %%Y'"); o[strcspn(o, "\n")] = 0; doc_insert(&doc, o); }
            else if (c >= 0) { Ev q = { .type = EV_KEY, .key = k[c], .mods = ControlMask }; doc_event(&doc, &q, 0, 0, 0, 0); }
            e.type = EV_TICK;
            continue;
        }
        if (act == 1 && may_leave()) { doc_set(&doc, ""); path[0] = 0; look(); }
        if (act == 2 && may_leave()) {
            char p[1200];
            snprintf(p, sizeof p, "%s", path[0] ? path : "");
            if (path[0]) *strrchr(p, '/') = 0; else snprintf(p, sizeof p, "%s/Documents", home_dir());
            if (ask_file("Open text", p, sizeof p, 0, "")) { if (doc_load(&doc, p)) { strcpy(path, p); look(); } else ask("Nisaba", "nisaba", "This file can't be opened.", "OK", NULL, NULL); }
        }
        if (act == 3 || act == 4) save(act == 4);
        if (act == 5) { finding = 1; char *s = doc_selection(&doc); if (*s && !strchr(s, '\n')) field_set(&find, s); free(s); find.all = 1; }
        if (act == 6 || act == 7) { if (!find.s[0]) finding = 1; else if (!doc_find(&doc, find.s, act == 7)) say("Not found."); }
        if (act == 9 && may_leave()) return 0;
        if (act == 10) { doc.wrap = !doc.wrap; conf_set("text-wrap", doc.wrap ? "1" : "0"); }
        if (act == 11) { doc.numbers = !doc.numbers; conf_set("text-numbers", doc.numbers ? "1" : "0"); }
        if (act || e.type == EV_KEY || e.type == EV_DOWN || (e.type == EV_MOVE && doc.dragging)) { e.type = EV_TICK; if (act) continue; }
        ui = NULL;
        z_next(1000, &e);
    }
}
