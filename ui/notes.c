/* Messages in the corner of the screen. Any program can send them (org.freedesktop.Notifications). Also: zigui say */
#include "z16.h"
#include <dbus/dbus.h>
#include <poll.h>
#include <time.h>
#include <unistd.h>

enum { MAXN = 5, W = 232 };
static int covered(void) { return XGetSelectionOwner(zd, A("_ZIGGURAT_SAVER")) || XGetSelectionOwner(zd, A("_ZIGGURAT_LOCK")) || XGetSelectionOwner(zd, A("_ZIGGURAT_BYE")); }   /* nothing shows up on a locked screen */

typedef struct { int shown; unsigned id; char title[120], text[4][60], icon[40]; int lines, h, urgent; long until; Win *w; } Note;
static Note note[MAXN];
static int n;
static unsigned last_id;
static DBusConnection *bus;

static void place(void) {
    int y = zmy / zscale + 17;
    for (int i = 0; i < n; i++) {
        XMoveWindow(zd, note[i].w->id, zmx + zmw - (W + 9) * zscale, y * zscale);
        y += note[i].h + 8;
    }
}

static void gone(int i, unsigned why) {
    DBusMessage *m = dbus_message_new_signal("/org/freedesktop/Notifications", "org.freedesktop.Notifications", "NotificationClosed");
    if (m && bus) { dbus_message_append_args(m, DBUS_TYPE_UINT32, &note[i].id, DBUS_TYPE_UINT32, &why, DBUS_TYPE_INVALID); dbus_connection_send(bus, m, NULL); }
    if (m) dbus_message_unref(m);
    z_close(note[i].w);
    memmove(note + i, note + i + 1, sizeof *note * (--n - i));
    place();
}

static void draw(Note *t) {
    zg = t->w;
    int w = t->w->w, h = t->h, hot = ui_mx >= 0 && ui && ui->win == t->w;
    rect(0, 0, w, t->w->h, PIC(BLACK));
    rect(0, 0, W, h, WHITE);
    frame(0, 0, W, h, t->urgent ? RED : PURPLE);
    frame(2, 2, W - 4, h - 4, t->urgent ? RED : PURPLE);
    icon(9, h / 2 - 8, icon_rows(t->icon) ? t->icon : "bell");
    textn(32, 8, t->title, 23, t->urgent ? RED : PURPLE, CLEAR);
    for (int i = 0; i < t->lines; i++) text(32, 19 + i * 10, t->text[i], BLUE, CLEAR);
    if (hot) text(W - 12, 5, "x", RED, CLEAR);
    z_present(t->w);
}

static void plain(const char *in, char *out, int cap) {     /* messages may contain a little HTML */
    int k = 0;
    for (; *in && k < cap - 1; in++) {
        if (*in == '<') { const char *e = strchr(in, '>'); if (e) { in = e; continue; } }
        if (*in == '&') { static const char *const t[][2] = { { "&amp;", "&" }, { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" }, { "&apos;", "'" }, { "&#39;", "'" } }; int j = 0; for (; j < 6; j++) if (!strncmp(in, t[j][0], strlen(t[j][0]))) break; if (j < 6) { out[k++] = t[j][1][0]; in += strlen(t[j][0]) - 1; continue; } }
        out[k++] = *in;
    }
    out[k] = 0;
}

static unsigned add(unsigned replaces, const char *title, const char *body, const char *ic, int ms, int urgent) {
    int i = 0;
    char b[600];
    while (i < n && (note[i].id != replaces || !replaces)) i++;
    if (i < n) { z_close(note[i].w); } else { if (n == MAXN) gone(0, 1); i = n++; note[i].id = ++last_id; }
    Note *t = &note[i];
    plain(title, t->title, sizeof t->title);
    plain(body, b, sizeof b);
    snprintf(t->icon, sizeof t->icon, "%s", ic);
    t->urgent = urgent;
    t->lines = 0;
    for (const char *s = b; *s && t->lines < 4;) {          /* wrap at 23 letters */
        int k = 0, cut = -1;
        const char *p = s;
        while (*p && *p != '\n' && k < 23) { if (*p == ' ') cut = p - s; utf8_next(&p); k++; }
        int len = p - s;
        if (*p && *p != '\n' && *p != ' ' && cut > 0) len = cut;
        snprintf(t->text[t->lines++], 60, "%.*s", len, s);
        s += len;
        if (*s == ' ' || *s == '\n') s++;
    }
    t->h = 26 + t->lines * 10;
    if (ms < 0) ms = urgent ? 20000 : 5000 + (int)strlen(b) * 40;
    t->until = ms == 0 ? z_ms() + 86400000 : z_ms() + ms;
    t->w = z_open("note", "Message", zlw - W - 9, 17, W + 4, t->h + 4, Z_POPUP | Z_FIXED);
    z_shadow_shape(t->w, 4);
    draw(t);
    place();
    t->shown = !covered();
    if (t->shown) XMapRaised(zd, t->w->id);
    draw(t);
    char p[600], when[30];
    time_t now = time(NULL);
    FILE *f = fopen(data_path("messages", p, sizeof p), "a");       /* kept, so that nothing is missed */
    strftime(when, sizeof when, "%m-%d %H:%M", localtime(&now));
    if (f) { for (char *q = b; *q; q++) if (*q == '\n') *q = ' '; fprintf(f, "%s  %s: %s\n", when, t->title, b); fclose(f); }
    return t->id;
}

static DBusHandlerResult answer(DBusConnection *c, DBusMessage *m, void *u) {
    (void)u;
    DBusMessage *r = NULL;
    const char *k = dbus_message_get_member(m), *i = dbus_message_get_interface(m);
    if (dbus_message_get_type(m) != DBUS_MESSAGE_TYPE_METHOD_CALL || !k) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    if (i && !strcmp(i, "org.freedesktop.DBus.Peer")) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    if (!strcmp(k, "Notify")) {
        const char *app = "", *ic = "", *title = "", *body = "";
        unsigned id = 0;
        int ms = -1, urgent = 0;
        DBusMessageIter it, a, e, v;
        dbus_message_iter_init(m, &it);
#define NEXT(T, x) if (dbus_message_iter_get_arg_type(&it) == T) dbus_message_iter_get_basic(&it, &x); dbus_message_iter_next(&it)
        NEXT(DBUS_TYPE_STRING, app); NEXT(DBUS_TYPE_UINT32, id); NEXT(DBUS_TYPE_STRING, ic); NEXT(DBUS_TYPE_STRING, title); NEXT(DBUS_TYPE_STRING, body);
        dbus_message_iter_next(&it);
        if (dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_ARRAY) {
            dbus_message_iter_recurse(&it, &a);
            while (dbus_message_iter_get_arg_type(&a) == DBUS_TYPE_DICT_ENTRY) {
                const char *key = "";
                dbus_message_iter_recurse(&a, &e);
                dbus_message_iter_get_basic(&e, &key);
                dbus_message_iter_next(&e);
                dbus_message_iter_recurse(&e, &v);
                if (!strcmp(key, "urgency") && dbus_message_iter_get_arg_type(&v) == DBUS_TYPE_BYTE) { unsigned char q; dbus_message_iter_get_basic(&v, &q); urgent = q == 2; }
                dbus_message_iter_next(&a);
            }
            dbus_message_iter_next(&it);
        }
        if (dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_INT32) dbus_message_iter_get_basic(&it, &ms);
        if (!icon_rows(ic)) ic = strcasestr(app, "firefox") ? "web" : "bell";
        id = add(id, title, body, ic, ms, urgent);
        play_sound(urgent ? "error" : "note");
        r = dbus_message_new_method_return(m);
        dbus_message_append_args(r, DBUS_TYPE_UINT32, &id, DBUS_TYPE_INVALID);
    } else if (!strcmp(k, "CloseNotification")) {
        unsigned id = 0;
        dbus_message_get_args(m, NULL, DBUS_TYPE_UINT32, &id, DBUS_TYPE_INVALID);
        for (int j = 0; j < n; j++) if (note[j].id == id) { gone(j, 3); break; }
        r = dbus_message_new_method_return(m);
    } else if (!strcmp(k, "GetCapabilities")) {
        const char *cap[] = { "body" }, **p = cap;
        r = dbus_message_new_method_return(m);
        dbus_message_append_args(r, DBUS_TYPE_ARRAY, DBUS_TYPE_STRING, &p, 1, DBUS_TYPE_INVALID);
    } else if (!strcmp(k, "GetServerInformation")) {
        const char *a = "Ziggurat", *b = "ZigguratOS", *v = "2.0", *s = "1.2";
        r = dbus_message_new_method_return(m);
        dbus_message_append_args(r, DBUS_TYPE_STRING, &a, DBUS_TYPE_STRING, &b, DBUS_TYPE_STRING, &v, DBUS_TYPE_STRING, &s, DBUS_TYPE_INVALID);
    } else r = dbus_message_new_error(m, DBUS_ERROR_UNKNOWN_METHOD, "not known here");
    if (r) { dbus_connection_send(c, r, NULL); dbus_message_unref(r); }
    return DBUS_HANDLER_RESULT_HANDLED;
}

int notes_main(int argc, char **argv) {
    (void)argc; (void)argv;
    DBusError er;
    dbus_error_init(&er);
    bus = dbus_bus_get(DBUS_BUS_SESSION, &er);
    if (!bus) { sleep(5); return 1; }
    int k = dbus_bus_request_name(bus, "org.freedesktop.Notifications", DBUS_NAME_FLAG_REPLACE_EXISTING | DBUS_NAME_FLAG_DO_NOT_QUEUE, &er);
    if (k != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER && k != DBUS_REQUEST_NAME_REPLY_ALREADY_OWNER) { sleep(5); return 1; }
    z_init();
    static const DBusObjectPathVTable vt = { .message_function = answer };
    dbus_connection_register_object_path(bus, "/org/freedesktop/Notifications", &vt, NULL);
    dbus_connection_set_exit_on_disconnect(bus, TRUE);
    int fd = -1;
    dbus_connection_get_unix_fd(bus, &fd);
    for (;;) {
        struct pollfd p[2] = { { ConnectionNumber(zd), POLLIN, 0 }, { fd, POLLIN, 0 } };
        dbus_connection_flush(bus);
        if (!XPending(zd) && dbus_connection_get_dispatch_status(bus) != DBUS_DISPATCH_DATA_REMAINS) poll(p, 2, n ? 250 : 5000);
        dbus_connection_read_write(bus, 0);
        while (dbus_connection_dispatch(bus) == DBUS_DISPATCH_DATA_REMAINS) {}
        while (XPending(zd)) {
            Ev e;
            if (z_next(0, &e) == EV_TICK) break;
            ui = &e;
            int i = 0;
            while (i < n && note[i].w != e.win) i++;
            if (e.type == EV_THEME) for (int j = 0; j < n; j++) draw(&note[j]);
            if (i < n && e.type == EV_DOWN) { gone(i, 2); break; }
            if (i < n && e.type == EV_MOVE) { note[i].until = z_ms() + 3000; draw(&note[i]); }
            ui = NULL;
        }
        for (int i = 0; i < n; i++) if (z_ms() > note[i].until) { gone(i, 1); break; }
        if (n && !covered()) for (int i = 0; i < n; i++) { if (note[i].shown) XRaiseWindow(zd, note[i].w->id); else { XMapRaised(zd, note[i].w->id); note[i].shown = 1; note[i].until = z_ms() + 6000; } }
        else for (int i = 0; i < n; i++) note[i].until = z_ms() + 6000;
        XFlush(zd);
    }
}

int say_main(int argc, char **argv) {           /* zigui say "Title" "Text" icon */
    if (argc < 2) { fprintf(stderr, "usage: zigui say <title> [text] [icon]\n"); return 2; }
    DBusError er;
    dbus_error_init(&er);
    DBusConnection *c = dbus_bus_get(DBUS_BUS_SESSION, &er);
    const char *app = "ZigguratOS", *title = argv[1], *body = argc > 2 ? argv[2] : "", *ic = argc > 3 ? argv[3] : "logo";
    unsigned id = 0;
    int ms = -1;
    if (!c) { printf("%s: %s\n", title, body); return 1; }
    DBusMessage *m = dbus_message_new_method_call("org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications", "Notify");
    DBusMessageIter it, a;
    dbus_message_iter_init_append(m, &it);
    dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &app);
    dbus_message_iter_append_basic(&it, DBUS_TYPE_UINT32, &id);
    dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &ic);
    dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &title);
    dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &body);
    dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "s", &a);
    dbus_message_iter_close_container(&it, &a);
    dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "{sv}", &a);
    dbus_message_iter_close_container(&it, &a);
    dbus_message_iter_append_basic(&it, DBUS_TYPE_INT32, &ms);
    DBusMessage *r = dbus_connection_send_with_reply_and_block(c, m, 4000, &er);
    return r ? 0 : 1;
}
