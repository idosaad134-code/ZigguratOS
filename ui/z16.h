/* z16: a tiny 16-colour toolkit on top of plain Xlib.
 * Everything is drawn in "fat pixels": one logical pixel is zscale real ones. */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>

/* Colours. 0-15 are the window colours of the current theme: WHITE is the paper, BLUE the ink, and so on.
 * PIC() is the same colour from the theme's picture set, VGAC() the real VGA colour in every theme. */
enum { BLACK, BLUE, GREEN, CYAN, RED, PURPLE, BROWN, LGRAY,
       DGRAY, LBLUE, LGREEN, LCYAN, LRED, LPURPLE, YELLOW, WHITE };
#define PIC(c) ((c) + 16)
#define VGAC(c) ((c) + 32)
enum { HBG = 48, HFG = 49, SEE = 50, CLEAR = 255 };     /* chosen line: background, text; SEE = see through */

enum { Z_FIXED = 1, Z_DOCK = 2, Z_POPUP = 4, Z_DIALOG = 8, Z_DESKTOP = 16, Z_SEE = 32 };
enum { EV_TICK, EV_KEY, EV_DOWN, EV_UP, EV_MOVE, EV_WHEEL, EV_RESIZE, EV_CLOSE, EV_OTHER, EV_THEME };

typedef struct {
    Window id;
    int w, h;               /* logical size */
    uint8_t *px, *shown;    /* colour numbers: wanted, and last sent to the screen */
    XImage *img;
    void *shm;              /* the picture is in memory that the screen program can read directly */
    int busy;               /* it may still be reading */
    int full;               /* repaint everything next time */
    uint32_t *under;        /* what was behind a see-through window (real pixels) */
    uint32_t *rgb;          /* a full-colour picture laid over the window (real pixels) */
    int rx, ry, rw, rh;
} Win;

typedef struct {
    int type, x, y, button;
    Win *win;
    KeySym key;             /* always from the first (English) keyboard layout */
    int ch;                 /* plain ASCII character, or 0 */
    char text[8];           /* what the key types in the current language */
    unsigned mods;
    XEvent xe;
} Ev;
#define CTRL(e) (((e)->mods & ControlMask) != 0)
#define SHIFT(e) (((e)->mods & ShiftMask) != 0)
#define ALT(e) (((e)->mods & Mod1Mask) != 0)

extern Display *zd;
extern Window zroot;
extern int zscale;
extern int zmx, zmy, zmw, zmh;      /* main monitor, real pixels */
extern int zlw, zlh;                /* main monitor, logical pixels */
extern Win *zg;                     /* surface the drawing calls below use */

void z_init(void);
Win *z_open(const char *cls, const char *title, int x, int y, int w, int h, unsigned flags);
void z_close(Win *w);
void z_title(Win *w, const char *title);
void z_icon(Win *w, const char *name);
void z_shadow_shape(Win *w, int shadow);
void z_present(Win *w);
void z_rgb(Win *w, int x, int y, int rw, int rh, uint32_t *px);     /* logical position, real size; NULL removes it */
int z_next(int ms, Ev *e);          /* waits up to ms; EV_TICK when time is up */
int z_settings(const XEvent *x);         /* for those who empty the queue themselves */
long z_ms(void);
void z_grab(Win *w);
Win *z_app(const char *cls, const char *title, const char *icon, int w, int h, unsigned flags);     /* open and show */

/* themes and settings (~/.config/ziggurat/settings, one name=value per line) */
int theme_count(void);
const char *theme_name(int i), *theme_title(int i), *theme_about(int i);
int theme_now(void);
void theme_set(const char *name);
void theme_colours(int i, uint32_t ui[16], uint32_t pic[16]);
uint32_t colour_rgb(int c);
char *conf_get(const char *key, const char *def);       /* free() it */
int conf_int(const char *key, int def);
void conf_set(const char *key, const char *value);
void settings_changed(void);                            /* tells every open window */

void pset(int x, int y, int c);
int pget(int x, int y);
void rect(int x, int y, int w, int h, int c);
void frame(int x, int y, int w, int h, int c);
void line(int x0, int y0, int x1, int y1, int c);
void shade(int x, int y, int w, int h, int c);
int dither(int x, int y, int a, int b, double t);
int text(int x, int y, const char *s, int fg, int bg);
int textn(int x, int y, const char *s, int max, int fg, int bg);
int textf(int x, int y, int fg, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
int text_right(int right, int y, const char *s, int fg);
void bigtext(int x, int y, const char *s, int fg, int scale);
int ulen(const char *s);
unsigned utf8_next(const char **p);
void letter(int x, int y, unsigned c, int fg);
#include "bidi.h"
void icon(int x, int y, const char *name);
void icon_big(int x, int y, const char *name, int k);
const char *const *icon_rows(const char *name);
void box(int x, int y, int cols, int rows, const char *title, int edge, int bg);
void bar(int x, int y, int cells, int pct, int fg, int bg);
void wedge(int x, int y, int kind, int c);              /* one cuneiform mark */
void wedges(int x, int y, int w, int c, unsigned seed); /* a decorative line of them */

/* Buttons act on mouse-down. ui is the event being handled (may be NULL). */
extern Ev *ui;
extern int ui_mx, ui_my;
int over(int x, int y, int w, int h);
int hit(int x, int y, int w, int h);
int hit2(int x, int y, int w, int h);                   /* right button */
int dblclick(void);                                     /* was this click the second of two? */
int button(int x, int y, const char *label, int fg, int bg);
int bwidth(const char *label);
int check(int x, int y, const char *label, int on);
int tabs(int x, int y, const char *const *names, int now);      /* returns the chosen tab */
int vscroll(int x, int y, int h, int total, int page, int *off);
int slider(int x, int y, int cells, int value, int max, int col);  /* new value, or -1 */

/* one-line text field */
typedef struct { char s[600]; int cur, all; } Field;
void field_set(Field *f, const char *s);
int field_key(Field *f, Ev *e);                         /* 1 if the text changed */
void field_draw(Field *f, int x, int y, int w, int focus, int secret);

/* menus and small windows that wait for an answer */
typedef struct Item { const char *label; const struct Item *sub; int off; const char *key; } Item;   /* label "-" is a line, NULL ends the list */
int popup(const Item *it, int rx, int ry);              /* root position; returns index, sub items as (i+1)*100+j, -1 for nothing */
int popup_here(const Item *it);                         /* at the mouse pointer */
int ask(const char *title, const char *icon, const char *msg, const char *b1, const char *b2, const char *b3);   /* 0,1,2 or -1 */
int ask_text(const char *title, const char *label, char *buf, int cap, int secret);
int ask_file(const char *title, char *path, int cap, int save, const char *exts);   /* exts like ".png.bmp", "" for all, "/" for folders */
int ask_list(const char *title, const char *lines, char *code, int cap);     /* lines "code<TAB>what to show"; with a search field */
void pick_city(void);                                                    /* control.c: time zone and keyboards */
void pick_keyboards(void);
void clip_set(const char *s);
char *clip_get(void);                                   /* free() it */

/* text editor */
typedef struct {
    char **ln; int n, cap;
    int cx, cy, ax, ay;                                 /* cursor and other end of the selection (bytes, line) */
    int top, tops;                                      /* first line on screen, and which wrapped part of it */
    int wrap, numbers, dirty, readonly, mark;           /* mark: line to point at, or -1 */
    int cols, rows, bx, by, dragging, wantx;
    struct { char *t; int cx, cy; } undo[80]; int nundo, uat; int typing;
    void (*paint)(const char *line, int len, uint8_t *col, int *state);    /* colours for a line */
} Doc;
void doc_new(Doc *d);
void doc_set(Doc *d, const char *text);
char *doc_text(const Doc *d);                           /* free() it */
int doc_load(Doc *d, const char *path);
int doc_save(Doc *d, const char *path);
int doc_event(Doc *d, Ev *e, int x, int y, int w, int h);       /* 1 if it used the event */
void doc_draw(Doc *d, int x, int y, int w, int h, int focus);
int doc_find(Doc *d, const char *what, int back);
void doc_insert(Doc *d, const char *s);
char *doc_selection(const Doc *d);
void doc_goto(Doc *d, int line, int col);

typedef struct Job { volatile int state, code; char *argv[14]; char out[65536]; } Job;
enum { JOB_IDLE, JOB_RUNNING, JOB_DONE };
void job_start(Job *j, const char *const *argv);
int run_wait(const char *const *argv, char *out, int cap);  /* exit code, output captured */
int sh_out(char *out, int cap, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
void launch(const char *cmd);                               /* start and forget */
void open_path(const char *path);                           /* with the usual program */
void play_sound(const char *name);
void notify(const char *title, const char *msg, const char *icon);
char *data_path(const char *name, char *buf, int cap);
int full_path(const char *name, char *out, int cap);          /* like realpath, for buffers of any size */
void z_single(const char *name);                         /* leaves if this part is open already, and closes it */
char *conf_path(const char *name, char *buf, int cap);
char *quote(const char *s);                                 /* safe inside sh -c '...'; free() it */
const char *home_dir(void);
const char *size_text(double bytes, char *buf);

/* pictures */
typedef struct { int w, h; uint32_t *px; } Pic;             /* 0xRRGGBB */
int pic_load(const char *path, Pic *p);
int pic_save(const char *path, const Pic *p);
void pic_dither(const Pic *in, int w, int h, uint8_t *out, int how);    /* to VGA numbers; how: 0 plain, 1 ordered, 2 spread */
void wall_paint(uint8_t *px, int w, int h, const char *name);           /* background by name, or a picture file */
extern const char *const wall_names[][2];

/* other programs' windows */
typedef struct { Window w; char title[200]; int desk, hidden, x, y, ww, hh; } Task;
void *wm_prop(Window w, Atom a, Atom type, unsigned long *n);
int wm_has(Window w, const char *prop, const char *value);
void wm_tell(Window w, const char *type, long a, long b, long c, long d, long e);
long wm_number(Window w, const char *prop, long def);
int wm_tasks(Task *t, int max);
Window wm_active(void);
Atom A(const char *name);

/* the apps that come with the system */
typedef struct { const char *id, *icon, *name, *what, *cmd; } AppInfo;
extern const AppInfo zapps[];
extern const int nzapps;
typedef struct { char name[80], exec[300], icon[40]; int term; } App;
int read_apps(App **list);                                  /* everything else that is installed */
void start_app(const App *a);

/* files */
const char *file_icon(const char *path, int dir);
const char *file_kind(const char *path, int dir);
int file_trash(const char *path);                           /* 1 when it went well */
void file_clip(const char *how, char *const *paths, int n); /* how: "copy" or "move" */
int file_paste(const char *folder, char *err, int cap);     /* number of files, or -1 */
int file_clip_full(void);
int file_new(const char *folder, int dir, char *path, int cap);
int file_rename(const char *path);
void file_info(const char *path);
int trash_count(void);
void trash_empty(void);
extern const char *const PICTURES, *const SOUNDS, *const VIDEOS, *const ARCHIVES;
int has_ext(const char *name, const char *list);

int screen_modes(char list[][24], int max, int *now);       /* sizes the main monitor can show */

/* Ziggurat Script, for the editors */
const char *zs_usage(const char *name);
const char *zs_function(int i);
void zs_paint(const char *line, int len, uint8_t *col, int *state);

int tool(int *x, int y, const char *label, int col);        /* a toolbar button; moves x to the next one */
int leave_unsaved(Doc *d, const char *what);                /* 0 save first, 1 throw away, -1 stay */
