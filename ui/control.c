/* Temple Control: every setting in one place, in the style of a BIOS setup screen. Also the "keep this screen size?" question. */
#include "z16.h"
#include <ctype.h>
#include <dirent.h>
#include <pwd.h>
#include <time.h>
#include <unistd.h>

enum { INFO, PICK, DO, SLIDE };
typedef struct Row { int kind; const char *name, *key, *def, *choices, *help, *cmd; void (*act)(struct Row *); const char *(*info)(void); } Row;
#define ONOFF "1:On|0:Off"
static char buf[8][300];
static int nb;
static char *slot(void) { nb = (nb + 1) & 7; return buf[nb]; }
static const char *first_line(char *o) { o[strcspn(o, "\n")] = 0; return o; }
static int root(char *o, int cap, const char *cmd) { return sh_out(o, cap, "sudo -n %s", cmd); }

/* ------------------------------------------------------------- values that are shown */
static const char *i_version(void) { static char o[200]; if (!o[0]) { sh_out(o, sizeof o, ". /etc/os-release; echo $PRETTY_NAME"); first_line(o); } return o; }
static const char *i_time(void) { char *o = slot(); time_t t = time(NULL); strftime(o, 300, conf_int("clock12", 0) ? "%a %d %b %Y %I:%M:%S %p" : "%a %d %b %Y %H:%M:%S", localtime(&t)); return o; }
static const char *slow(int k, const char *cmd) {           /* asked at most every few seconds */
    static char o[12][300];
    static long next[12];
    if (z_ms() >= next[k]) { sh_out(o[k], 300, "%s", cmd); first_line(o[k]); next[k] = z_ms() + 5000; }
    return o[k];
}
static const char *i_zone(void) { return slow(0, "timedatectl show -p Timezone --value 2>/dev/null || cat /etc/timezone"); }
static const char *i_keys(void) { return slow(1, "cat ~/.config/keyboards 2>/dev/null || cat /etc/ziggurat-keyboards"); }
static const char *i_name(void) { return slow(2, "hostname"); }
static const char *i_net(void) { return slow(3, "nmcli -t -f NAME,TYPE con show --active 2>/dev/null | grep -v ':loopback' | head -1 | sed 's/:802-11-wireless/ (WiFi)/; s/:802-3-ethernet/ (cable)/' | grep . || echo 'Nothing'"); }
static const char *i_ports(void) { return slow(4, "sudo -n /usr/local/lib/ziggurat/firewall list"); }
static const char *i_protect(void) { return access("/run/ziggurat/nosave", F_OK) == 0 ? "Nothing is saved this time" : access("/run/ziggurat/locked", F_OK) == 0 ? "On" : slow(5, "sudo -n /usr/local/lib/ziggurat/protect status"); }
static const char *i_checked(void) { return slow(6, "ziggurat-update when"); }
static const char *i_people(void) { return slow(7, "awk -F: '$3 >= 1000 && $3 < 60000 { n++ } END { print n }' /etc/passwd"); }
static const char *i_size(void) { static char o[40]; static long t; if (z_ms() > t) { char m[20][24]; int now, n = screen_modes(m, 20, &now); snprintf(o, sizeof o, "%s", n && now >= 0 ? m[now] : "?"); t = z_ms() + 3000; } return o; }
static const char *i_always(void) { return "Always read only"; }

/* ------------------------------------------------------------- things to do */
void pick_city(void) {
    static char o[60000];
    char c[100];
    snprintf(c, sizeof c, "%s", i_zone());
    sh_out(o, sizeof o, "awk -F'\\t' 'FNR == NR { if ($0 !~ /^#/) land[$1] = $2; next } !/^#/ { city = $3; sub(/.*\\//, \"\", city); gsub(\"_\", \" \", city); print $3 \"\\t\" city \", \" land[$1] }' /usr/share/zoneinfo/iso3166.tab /usr/share/zoneinfo/zone.tab | sort -t'\t' -k2");
    if (!ask_list("Where are you?", o, c, sizeof c)) return;
    char q[200], e[300];
    snprintf(q, sizeof q, "timedatectl set-timezone '%s'", c);
    if (root(e, sizeof e, q)) ask("Time zone", "utu", "The time zone could not be changed.", "OK", NULL, NULL);
    sh_out(e, sizeof e, "pkill -u %d -f '^zigui bar'", (int)getuid());
    tzset();
}
static void d_zone(Row *r) { (void)r; pick_city(); }
void pick_keyboards(void) {
    static char o[60000];
    char now[100], c[40] = "", all[120] = "";
    snprintf(now, sizeof now, "%s", i_keys());
    sh_out(o, sizeof o, "sed -n '/^! layout/,/^$/{/^!/d;/^$/d;s/^ *\\([^ ]*\\)  *\\(.*\\)$/\\1\\t\\2/p}' /usr/share/X11/xkb/rules/evdev.lst | sort -t'\t' -k2");
    snprintf(c, sizeof c, "%.*s", (int)strcspn(now, ","), now);
    for (int i = 0; i < 4; i++) {
        if (!ask_list(i ? "Another keyboard language?" : "Your keyboard's language", o, c, sizeof c)) { if (!i) return; break; }
        static const char *const other = " il ru ua by bg mk rs gr ara iq sy af ir am ge in bd np lk th kh la mm mn kz kg tj pk dz et mv ";
        char w[50];
        snprintf(w, sizeof w, " %s ", c);
        if (!i && strstr(other, w)) { strcpy(all, "us,"); i++; }         /* passwords and commands need Latin letters */
        strncat(all, c, sizeof all - strlen(all) - 2);
        if (i == 3 || ask("Keyboard", "keyboard", "Add another language to switch to? Alt+Shift switches between them.", "No, done", "Add one", NULL) != 1) break;
        strcat(all, ",");
        c[0] = 0;
    }
    if (all[strlen(all) - 1] == ',') all[strlen(all) - 1] = 0;
    char e[300];
    sh_out(e, sizeof e, "mkdir -p ~/.config; echo '%s' > ~/.config/keyboards; setxkbmap -layout '%s' -option '' -option grp:alt_shift_toggle; pkill -u %d -f '^zigui bar'", all, all, (int)getuid());
}
static void d_keys(Row *r) { (void)r; pick_keyboards(); }
static void d_name(Row *r) {
    char n[60], c[200], o[300];
    (void)r;
    snprintf(n, sizeof n, "%.50s", i_name());
    if (!ask_text("Computer name", "Letters, numbers and -", n, sizeof n, 0)) return;
    for (char *p = n; *p; p++) if (!isalnum((unsigned char)*p) && *p != '-') *p = '-';
    if (!n[0]) return;
    snprintf(c, sizeof c, "sh -c 'echo %s > /etc/hostname; hostname %s; sed -i \"s/^127.0.1.1.*/127.0.1.1 %s/\" /etc/hosts'", n, n, n);
    root(o, sizeof o, c);
}
static void d_size(Row *r) {
    static char m[24][24], o[1500];
    int now, n = screen_modes(m, 24, &now);
    char c[40] = "", q[80];
    (void)r;
    o[0] = 0;
    for (int i = 0; i < n; i++) sprintf(o + strlen(o), "%s\t%s%s\n", m[i], m[i], i == now ? "  (now)" : "");
    if (now >= 0) strcpy(c, m[now]);
    if (n && ask_list("Screen size", o, c, sizeof c)) { snprintf(q, sizeof q, "ziggurat-screen %s", c); launch(q); }
}
static void d_port(Row *r) {
    char p[30] = "", c[120], o[300];
    (void)r;
    if (!ask_text("Open a door in the wall", "Port number (again to close it):", p, sizeof p, 0)) return;
    int n = atoi(p);
    if (n < 1 || n > 65535) { ask("Firewall", "control", "A port is a number from 1 to 65535.", "OK", NULL, NULL); return; }
    snprintf(c, sizeof c, "/usr/local/lib/ziggurat/firewall switch %d", n);
    root(o, sizeof o, c);
}
static int new_password(const char *who, char *pw, int cap) {
    char a[200] = "", t[120];
    snprintf(t, sizeof t, "New password for %.60s", who);
    pw[0] = 0;
    if (!ask_text(t, "Password (empty for none):", pw, cap, 1)) return 0;
    if (!pw[0]) return 1;
    if (!ask_text(t, "The same again:", a, sizeof a, 1)) return 0;
    if (strcmp(a, pw)) { ask("Password", "lock", "Those two are not the same.", "OK", NULL, NULL); return 0; }
    return 1;
}
static int people(const char *what, const char *who, const char *pw) {
    char *w = quote(who), c[400], o[400];
    snprintf(c, sizeof c, "sudo -n /usr/local/lib/ziggurat/people %s %s", what, w);
    free(w);
    FILE *f = popen(c, "w");
    if (!f) return 1;
    if (pw) fprintf(f, "%s\n", pw);
    int k = pclose(f);
    (void)o;
    if (k) ask("People", "user", "That didn't work. Names need small letters and have to be new.", "OK", NULL, NULL);
    return k;
}
static void d_person(Row *r) {
    char n[60] = "", pw[200];
    (void)r;
    if (!ask_text("Add a person", "Name (small letters):", n, sizeof n, 0) || !n[0]) return;
    for (char *p = n; *p; p++) *p = tolower((unsigned char)*p);
    if (!new_password(n, pw, sizeof pw)) return;
    int adm = ask("Add a person", "user", "May this person change the system, install things and see all settings?", "Yes", "No", NULL) == 0;
    if (!people(adm ? "add-admin" : "add", n, pw)) ask("Add a person", "user", "Done. Choose \"Ask who it is\" below, so that everybody can pick their own desktop.", "OK", NULL, NULL);
    memset(pw, 0, sizeof pw);
}
static void d_people(Row *r) {
    static char o[4000];
    char n[60] = "";
    (void)r;
    sh_out(o, sizeof o, "awk -F: '$3 >= 1000 && $3 < 60000 { print $1 \"\\t\" $1 }' /etc/passwd");
    if (!ask_list("People on this stick", o, n, sizeof n)) return;
    int me = !strcmp(n, getpwuid(getuid())->pw_name);
    int k = ask(n, "user", "What do you want to change?", "Password", me ? "Go back" : "Remove", me ? NULL : "Go back");
    if (k == 0) { char pw[200]; if (new_password(n, pw, sizeof pw) && !people("password", n, pw)) ask("Password", "lock", pw[0] ? "The new password is set." : "The password is gone.", "OK", NULL, NULL); memset(pw, 0, sizeof pw); }
    if (k == 1 && !me && ask(n, "user", "Remove this person and delete all their files?", "Remove", "Keep", NULL) == 0) people("remove", n, NULL);
}
static void d_protect(Row *r) {
    char o[400];
    (void)r;
    if (!access("/run/ziggurat/nosave", F_OK)) { ask("Protect", "lock", "Nothing is saved this time, so there is nothing to protect.", "OK", NULL, NULL); return; }
    if (!access("/run/ziggurat/locked", F_OK)) {
        int k = ask("Protect", "lock", "Your saved files are protected with a password.", "New password", "Switch it off", "Go back");
        if (k == 0) {
            char a[200] = "", b[200];
            if (!ask_text("Protect", "The password you use now:", a, sizeof a, 1) || !new_password("the stick", b, sizeof b)) return;
            if (strlen(b) < 4) { ask("Protect", "lock", "Please use at least 4 characters.", "OK", NULL, NULL); return; }
            FILE *f = popen("sudo -n /usr/local/lib/ziggurat/protect password >/dev/null 2>&1", "w");
            if (f) fprintf(f, "%s\n%s\n", a, b);
            ask("Protect", "lock", f && pclose(f) == 0 ? "The new password is set." : "The old password was not right.", "OK", NULL, NULL);
            memset(a, 0, sizeof a); memset(b, 0, sizeof b);
        }
        if (k == 1 && ask("Protect", "lock", "After a restart your files are turned back into normal files. That can take a few minutes.", "Restart now", "Later", "Go back") >= 0) { root(o, sizeof o, "/usr/local/lib/ziggurat/protect off"); launch("zigui bye restart"); }
        return;
    }
    int k = ask("Protect", "lock", "Your files on the stick will be locked with a password that you type at every start. Without it nobody can read them, and nobody can help you if you forget it. The PC restarts, asks for a new password and then moves your files.", "Restart now", "Later", "Go back");
    if (k == 0 || k == 1) { if (root(o, sizeof o, "/usr/local/lib/ziggurat/protect on")) ask("Protect", "lock", first_line(o)[0] ? o : "That can't be done here.", "OK", NULL, NULL); else if (k == 0) launch("zigui bye restart"); }
}
static void d_auto(Row *r) {
    char c[600];
    (void)r;
    snprintf(c, sizeof c, "f=~/.config/ziggurat/autostart; [ -e $f ] || printf '#!/bin/sh\\n# Every line here is started with the desktop. For example:\\n# web youtube.com &\\n' > $f; chmod +x $f; zigui nisaba $f");
    launch(c);
}
static void d_wall(Row *r) { char p[1200]; (void)r; snprintf(p, sizeof p, "%s/Pictures", home_dir()); if (ask_file("Choose a picture", p, sizeof p, 0, PICTURES)) { conf_set("wallpaper", p); settings_changed(); } }
static void d_welcome(Row *r) { (void)r; launch("zigui welcome"); }
static void d_recover(Row *r) { (void)r; ask("Recovery", "recover", "When something is broken: restart, and pick \"Recovery\" in the very first menu. There you can start without your settings, repair the stick, put a backup back, or save your files.", "OK", NULL, NULL); }

static Row main_[] = {
    { INFO, "System", .info = i_version, .help = "The version of ZigguratOS. Every version is named after an old city: 1.0 was Eridu, 2.0 is Uruk." },
    { INFO, "Time", .info = i_time, .help = "The time in your time zone. It is set over the internet." },
    { DO, "Time zone", .info = i_zone, .act = d_zone, .help = "Pick the city closest to you." },
    { PICK, "Clock", "clock12", "0", "0:24 hours|1:12 hours", "How the clock in the top line looks." },
    { DO, "Keyboard languages", .info = i_keys, .act = d_keys, .help = "Up to four. Alt+Shift switches between them." },
    { DO, "Computer name", .info = i_name, .act = d_name, .help = "Other PCs see this name, for example in Caravan." },
    { DO, "About this PC", .cmd = "zigui enki", .help = "What is inside this PC, and a test of all its parts." },
    { DO, "Welcome tour", .act = d_welcome, .help = "The window you saw at the first start." }, { 0 } };
static Row look[] = {
    { PICK, "Colours", "theme", "temple", "theme", "All windows, borders, terminals and Firefox change together. Firefox changes when you open it again." },
    { PICK, "Wallpaper", "wallpaper", "temple", "wall", "Drawn for your screen, pixel by pixel." },
    { DO, "Your own picture", .act = d_wall, .help = "Any photo. It is painted with the 16 colours." },
    { PICK, "Letters", "font", "classic", "classic:Classic PC|uruk:Uruk", "The letters in our own windows. Uruk was drawn for ZigguratOS, with little wedges like on a clay tablet.", "ziggurat-theme" },
    { PICK, "Window animations", "animations", "1", ONOFF, "Frames that fly when a window opens or closes." },
    { PICK, "See-through menus", "see-through", "1", ONOFF, "You can see what is behind a menu, dot by dot." },
    { PICK, "Sounds", "sounds", "1", ONOFF, "Start, messages, USB sticks, the trash ..." },
    { PICK, "Screensaver", "saver", "stars", "stars:Stars|logo:Bouncing temple|signs:Falling signs|none:Just black", "What you see when nobody touches the PC." },
    { PICK, "It starts after", "saver-minutes", "10", "1:1 minute|3:3 minutes|5:5 minutes|10:10 minutes|20:20 minutes|30:30 minutes|0:Never", "Videos that play full screen are never interrupted.", "ziggurat-idle" },
    { PICK, "Monitor sleeps after", "screen-off-minutes", "30", "5:5 minutes|10:10 minutes|30:30 minutes|60:1 hour|0:Never", "Saves power. Move the mouse to wake it up.", "ziggurat-idle" },
    { DO, "Show the screensaver", .cmd = "sleep 0.5; zigui saver", .help = "Have a look at it now." }, { 0 } };
static Row screen[] = {
    { DO, "Screen size", .info = i_size, .act = d_size, .help = "If the new size doesn't work, it goes back by itself after 10 seconds." },
    { PICK, "Size of everything", "scale", "auto", "auto:Fits by itself|2:Small|3:Big|4:Very big", "How big our pixels are. Windows change when you open them again.", "ziggurat-screen scale $V" },
    { SLIDE, "Brightness", "brightness", .help = "For laptops. The brightness keys work too." },
    { PICK, "Warm light", "warm", "0", "0:Off|1:A little|2:A lot", "Less blue light, nice in the evening.", "ziggurat-input" },
    { PICK, "Mouse speed", "mouse-speed", "0", "-0.7:Very slow|-0.35:Slow|0:Normal|0.35:Fast|0.7:Very fast", "Also for touchpads.", "ziggurat-input" },
    { PICK, "Touchpad: tap to click", "tap", "1", ONOFF, "Tap with one finger for a click, with two for the right button.", "ziggurat-input" },
    { PICK, "Scrolling", "natural", "0", "0:Like a wheel|1:Like a phone", "Which way the page moves.", "ziggurat-input" },
    { PICK, "Mouse hand", "left-hand", "0", "0:Right|1:Left", "Left swaps the two buttons.", "ziggurat-input" },
    { PICK, "Keys repeat", "repeat", "300 40", "500 20:Slowly|300 40:Normal|200 70:Fast|off:Never", "What happens when you hold a key down.", "ziggurat-input" }, { 0 } };
static Row net[] = {
    { INFO, "Connected to", .info = i_net, .help = "The network this PC uses now." },
    { DO, "WiFi", .cmd = "zigui wifi", .help = "Pick a network and type its password." },
    { DO, "More about networks", .cmd = "zterm -T 'Network settings' -e nmtui", .help = "Fixed addresses, VPN and other special things." },
    { PICK, "Firewall", "firewall", "1", ONOFF, "Nobody on the network can reach this PC, unless you asked for it. Leave this on.", "sudo -n /usr/local/lib/ziggurat/firewall $V" },
    { DO, "Open a door in the wall", .info = i_ports, .act = d_port, .help = "For games or servers that others have to reach. Type the port number." },
    { DO, "Caravan", .cmd = "zigui caravan", .help = "Send files to another ZigguratOS PC on the same network." },
    { DO, "Sound", .cmd = "zigui sound", .help = "Speakers, headphones, microphone and volume." }, { 0 } };
static Row who[] = {
    { DO, "People", .info = i_people, .act = d_people, .help = "Change a password or remove somebody." },
    { DO, "Add a person", .act = d_person, .help = "Everybody gets their own desktop, files and settings." },
    { PICK, "At the start", "login", "auto", "auto:Start right away|ask:Ask who it is", "\"Ask who it is\" shows a login screen after the PC starts. Set a password first.", "sudo -n /usr/local/lib/ziggurat/people login $V" },
    { PICK, "Lock after screensaver", "lock-saver", "0", "0:No|1:Yes", "Asks for your password when the screensaver ends. Win+L locks right away." },
    { DO, "Lock now", .cmd = "zigui lock", .help = "Without a password, any key unlocks it." }, { 0 } };
static Row safe[] = {
    { DO, "Protect saved files", .info = i_protect, .act = d_protect, .help = "Encrypts everything you save on the stick. If you lose the stick, nobody can read it." },
    { INFO, "Disks inside the PC", .info = i_always, .help = "Windows and its files are safe: ZigguratOS switches those disks to read only before anything else starts." },
    { DO, "Backup", .cmd = "zigui ark", .help = "Ark keeps a copy of your files somewhere else." },
    { DO, "When something breaks", .act = d_recover, .help = "What the Recovery menu can do." },
    { DO, "Logs", .cmd = "zigui watch 2", .help = "What the system wrote down." },
    { PICK, "Updates", "updates", "tell", "tell:Tell me|auto:Install by themselves|off:Never look", "\"Tell me\" looks once a day and sends a message. Fixes for Firefox matter most." },
    { DO, "Look for updates now", .info = i_checked, .cmd = "zterm -T Updates -hold -e update", .help = "Gets the newest Firefox, fixes and Tablet Market apps." },
    { PICK, "Shell at the start", "open-shell", "1", ONOFF, "Opens Ziggurat Shell when the desktop starts." },
    { DO, "Programs at the start", .act = d_auto, .help = "A list of your own programs that start with the desktop." }, { 0 } };
static const struct { const char *name, *id; Row *r; } tab[] = { { "Main", "main", main_ }, { "Look", "look", look }, { "Screen", "screen", screen }, { "Network", "net", net }, { "People", "people", who }, { "Safety", "safety", safe } };
enum { NT = 6 };

static const char *shown_value(const Row *r) {
    if (r->info) return r->info();
    if (r->kind != PICK) return "";
    char *v = conf_get(r->key, r->def), *o = slot();
    if (!strcmp(r->choices, "theme")) snprintf(o, 300, "%s", theme_title(theme_now()));
    else if (!strcmp(r->choices, "wall")) { snprintf(o, 300, "%s", strrchr(v, '/') ? strrchr(v, '/') + 1 : v); for (int i = 0; wall_names[i][0]; i++) if (!strcmp(wall_names[i][0], v)) snprintf(o, 300, "%s", wall_names[i][1]); }
    else {
        snprintf(o, 300, "%s", v);
        char c[500], *ctx;
        snprintf(c, sizeof c, "%s", r->choices);
        for (char *t = strtok_r(c, "|", &ctx); t; t = strtok_r(NULL, "|", &ctx)) { char *q = strrchr(t, ':'); if (q) { *q = 0; if (!strcmp(t, v)) snprintf(o, 300, "%s", q + 1); } }
    }
    free(v);
    return o;
}

static void change(Row *r, int by, int menu) {
    char *v = conf_get(r->key, r->def), c[900] = "", *code[24], *lab[24], *ctx;
    int n = 0, now = 0;
    if (!strcmp(r->choices, "theme")) for (int i = 0; i < theme_count(); i++) sprintf(c + strlen(c), "%s%s:%s", i ? "|" : "", theme_name(i), theme_title(i));
    else if (!strcmp(r->choices, "wall")) for (int i = 0; wall_names[i][0]; i++) sprintf(c + strlen(c), "%s%s:%s", i ? "|" : "", wall_names[i][0], wall_names[i][1]);
    else snprintf(c, sizeof c, "%s", r->choices);
    for (char *t = strtok_r(c, "|", &ctx); t && n < 24; t = strtok_r(NULL, "|", &ctx)) { char *q = strrchr(t, ':'); if (!q) continue; *q = 0; code[n] = t; lab[n] = q + 1; if (!strcmp(t, v)) now = n; n++; }
    int k = (now + by + n) % n;
    if (menu && n > 2) { Item m[25] = { 0 }; static char l[24][60]; for (int i = 0; i < n; i++) { snprintf(l[i], 60, "%s %s", i == now ? "•" : " ", lab[i]); m[i].label = l[i]; } k = popup_here(m); }
    if (k >= 0 && k != now) {
        if (!strcmp(r->key, "theme")) theme_set(code[k]);
        else {
            conf_set(r->key, code[k]);
            settings_changed();
            if (r->cmd) { char q[400]; const char *p = strstr(r->cmd, "$V"); if (p) snprintf(q, sizeof q, "%.*s%s%s", (int)(p - r->cmd), r->cmd, code[k], p + 2); else snprintf(q, sizeof q, "%s", r->cmd); launch(q); }
        }
        if (!strcmp(r->key, "sounds")) play_sound("note");
    }
    free(v);
}

static int bright(int set) {                    /* 0-100, or -1 without a backlight */
    char o[100];
    if (set >= 0) sh_out(o, sizeof o, "brightnessctl -q -n set %d%%", set < 3 ? 3 : set);
    if (sh_out(o, sizeof o, "brightnessctl -m -c backlight 2>/dev/null | cut -d, -f4")) return -1;
    return isdigit((unsigned char)o[0]) ? atoi(o) : -1;
}

static void wrapped(int x, int y, int cols, const char *s, int c) {
    while (*s) {
        int k = 0, cut = 0;
        while (s[k] && k < cols) { if (s[k] == ' ') cut = k; k++; }
        if (s[k] && s[k] != ' ' && cut) k = cut;
        char b[120];
        snprintf(b, sizeof b, "%.*s", k, s);
        text(x, y, b, c, CLEAR);
        y += 11;
        s += k;
        while (*s == ' ') s++;
    }
}

int control_main(int argc, char **argv) {
    int t = 0, sel = 0, off = 0, light = bright(-1);
    if (argc > 1) for (int i = 0; i < NT; i++) if (!strcmp(argv[1], tab[i].id)) t = i;
    Win *v = z_app("control", "Temple Control", "control", 564, 288, 0);
    Ev e = { .type = EV_TICK };
    for (;;) {
        int W = v->w, H = v->h, go = 0, by = 0, menu = 0, n = 0, side = W > 460 ? 168 : 0;
        Row *r = tab[t].r;
        while (r[n].name) n++;
        zg = v;
        ui = &e;
        if (e.type == EV_KEY) {
            KeySym k = e.key;
            if (k == XK_Escape || k == XK_F10) return 0;
            if (k == XK_Right || k == XK_Tab) { t = (t + 1) % NT; sel = off = 0; }
            if (k == XK_Left) { t = (t + NT - 1) % NT; sel = off = 0; }
            if (k == XK_Down) sel = (sel + 1) % n;
            if (k == XK_Up) sel = (sel + n - 1) % n;
            if (k == XK_Return || k == XK_space) go = 1;
            if (k == XK_plus || k == XK_equal || k == XK_KP_Add) by = 1;
            if (k == XK_minus || k == XK_KP_Subtract) by = -1;
            r = tab[t].r;
            for (n = 0; r[n].name; n++) {}
        }
        rect(0, 0, W, H, PIC(LGRAY));
        rect(0, 0, W, 13, PIC(CYAN));
        const char *head = "TEMPLE CONTROL - SETUP UTILITY";
        text(W / 2 - 15 * 8, 3, head, PIC(WHITE), CLEAR);
        wedges(6, 3, W / 2 - 15 * 8 - 14, PIC(BLUE), 5);
        wedges(W / 2 + 15 * 8 + 10, 3, W / 2 - 15 * 8 - 14, PIC(BLUE), 9);
        rect(0, 13, W, 14, PIC(BLUE));
        for (int i = 0, x = 8; i < NT; i++) {
            int w = ulen(tab[i].name) * 8 + 14, o = over(x, 13, w, 14);
            if (i == t || o) rect(x, 14, w, 13, i == t ? PIC(LGRAY) : PIC(LBLUE));
            text(x + 7, 17, tab[i].name, i == t ? PIC(BLUE) : PIC(o ? WHITE : LGRAY), CLEAR);
            if (hit(x, 13, w, 14)) { t = i; sel = off = 0; e.type = EV_TICK; r = tab[t].r; for (n = 0; r[n].name; n++) {} }
            x += w + 2;
        }
        int top = 34, bw = W - side - 16, rows = (H - top - 24) / 16;
        frame(4, 30, W - 8, H - 46, PIC(BLUE));
        frame(6, 32, W - 12, H - 50, PIC(BLUE));
        if (side) { rect(W - side - 4, 32, 1, H - 50, PIC(BLUE)); rect(W - side - 2, 32, 1, H - 50, PIC(BLUE)); }
        if (sel < off) off = sel;
        if (sel >= off + rows) off = sel - rows + 1;
        for (int i = off; i < n && i - off < rows; i++) {
            Row *q = &r[i];
            int y = top + 4 + (i - off) * 16, o = over(8, y - 3, bw, 15);
            if (o && e.type == EV_MOVE) sel = i;
            int s = i == sel, c = s ? PIC(WHITE) : q->kind == INFO ? PIC(DGRAY) : PIC(BLUE);
            if (s) rect(9, y - 3, bw - 2, 15, PIC(BLUE));
            text(16, y + 1, q->name, c, CLEAR);
            int vx = 16 + 23 * 8, fit = (bw - vx) / 8;
            if (q->kind == SLIDE) {
                if (light < 0) text(vx, y + 1, "This screen can't do that", s ? PIC(LGRAY) : PIC(DGRAY), CLEAR);
                else { int k = slider(vx, y + 1, fit - 5, light, 100, PIC(YELLOW)); if (k >= 0) { static long last; light = k; if (z_ms() - last > 60) { bright(k); last = z_ms(); } } textf(vx + (fit - 4) * 8, y + 1, c, "%d%%", light); }
            } else {
                char b[320];
                const char *w = shown_value(q);
                if (q->kind == PICK) snprintf(b, sizeof b, "[%s]", w); else snprintf(b, sizeof b, "%s", w[0] ? w : q->kind == DO ? "►" : "");
                textn(vx, y + 1, b, fit, c, CLEAR);
            }
            if (hit(8, y - 3, bw, 15)) { sel = i; go = q->kind != SLIDE; menu = 1; }
            if (hit2(8, y - 3, bw, 15) && q->kind == PICK) { sel = i; by = -1; }
        }
        if (n > rows) vscroll(bw + 1, top + 1, rows * 16, n, rows, &off);
        if (side) {
            wrapped(W - side + 6, 40, (side - 20) / 8, r[sel].help ? r[sel].help : "", PIC(BLUE));
            static const char *const k[][2] = { { "▲▼", "Choose" }, { "◄►", "Other page" }, { "Enter", "Change" }, { "+ -", "Next, last" }, { "F10", "Done" } };
            for (int i = 0; i < 5 && H > 220; i++) { text(W - side + 6, H - 76 + i * 11, k[i][0], PIC(WHITE), CLEAR); text(W - side + 54, H - 76 + i * 11, k[i][1], PIC(BLUE), CLEAR); }
        }
        rect(0, H - 13, W, 13, PIC(CYAN));
        text(W / 2 - 23 * 4 - 40, H - 10, "V2.0 Uruk   Everything is saved at once.", PIC(WHITE), CLEAR);
        z_present(v);
        if (e.type == EV_CLOSE) return 0;
        Row *q = &r[sel];
        if ((go || by) && q->kind == PICK) change(q, by ? by : 1, menu || (go && !by));
        else if (go && q->kind == DO) { if (q->act) q->act(q); else if (q->cmd) launch(q->cmd); }
        else if (by && q->kind == SLIDE && light >= 0) light = bright(light + by * 5 > 100 ? 100 : light + by * 5);
        if (go || by || e.type == EV_KEY || e.type == EV_DOWN) { e.type = EV_TICK; continue; }
        ui = NULL;
        z_next(1000, &e);
    }
}

int keep_main(int argc, char **argv) {          /* exit code 0: keep the new screen size */
    enum { W = 330, H = 78 };
    z_init();
    Win *v = z_open("ask", "Screen size", (zlw - W) / 2, (zlh - H) / 2, W, H, Z_FIXED | Z_DIALOG);
    XMapRaised(zd, v->id);
    long end = z_ms() + 10000;
    Ev e = { .type = EV_TICK };
    for (;;) {
        int left = (end - z_ms() + 999) / 1000;
        if (left <= 0) return 1;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        icon_big(10, 12, "screen", 2);
        textf(54, 14, BLUE, "Is %s good?", argc > 1 ? argv[1] : "this size");
        textf(54, 28, DGRAY, "It goes back in %d second%s.", left, left == 1 ? "" : "s");
        rect(54, 42, (W - 70) * (end - z_ms()) / 10000, 4, PURPLE);
        if (button(54, 54, "Keep it", WHITE, GREEN) || (e.type == EV_KEY && e.key == XK_Return)) return 0;
        if (button(130, 54, "Go back", WHITE, RED) || (e.type == EV_KEY && e.key == XK_Escape) || e.type == EV_CLOSE) return 1;
        z_present(v);
        z_next(100, &e);
    }
}
