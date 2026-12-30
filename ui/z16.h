/* z16: a tiny 16-colour toolkit on top of plain Xlib.
 * Everything is drawn in "fat pixels": one logical pixel is zscale real ones. */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>

enum { BLACK, BLUE, GREEN, CYAN, RED, PURPLE, BROWN, LGRAY,
       DGRAY, LBLUE, LGREEN, LCYAN, LRED, LPURPLE, YELLOW, WHITE, CLEAR = 255 };
enum { Z_FIXED = 1, Z_DOCK = 2, Z_POPUP = 4, Z_DIALOG = 8 };
enum { EV_TICK, EV_KEY, EV_DOWN, EV_UP, EV_MOVE, EV_WHEEL, EV_RESIZE, EV_CLOSE, EV_OTHER };

typedef struct {
    Window id;
    int w, h;               /* logical size */
    uint8_t *px, *shown;    /* colour numbers: wanted, and last sent to the screen */
    XImage *img;
    int full;               /* repaint everything next time */
} Win;

typedef struct {
    int type, x, y, button;
    Win *win;
    KeySym key;             /* always from the first (English) keyboard layout */
    int ch;                 /* plain ASCII character, or 0 */
    unsigned mods;
    XEvent xe;
} Ev;

extern Display *zd;
extern Window zroot;
extern int zscale;
extern int zmx, zmy, zmw, zmh;      /* main monitor, real pixels */
extern int zlw, zlh;                /* main monitor, logical pixels */
extern Win *zg;                     /* surface the drawing calls below use */

void z_init(void);
Win *z_open(const char *cls, const char *title, int x, int y, int w, int h, unsigned flags);
void z_title(Win *w, const char *title);
void z_icon(Win *w, const char *name);
void z_shadow_shape(Win *w, int shadow);
void z_present(Win *w);
int z_next(int ms, Ev *e);          /* waits up to ms; EV_TICK when time is up */
long z_ms(void);

void pset(int x, int y, int c);
void rect(int x, int y, int w, int h, int c);
void frame(int x, int y, int w, int h, int c);
void shade(int x, int y, int w, int h, int c);
int dither(int x, int y, int a, int b, double t);
int text(int x, int y, const char *s, int fg, int bg);
int textn(int x, int y, const char *s, int max, int fg, int bg);
void bigtext(int x, int y, const char *s, int fg, int scale);
int ulen(const char *s);
void icon(int x, int y, const char *name);
void box(int x, int y, int cols, int rows, const char *title, int edge, int bg);
void bar(int x, int y, int cells, int pct, int fg, int bg);

/* Buttons act on mouse-down. ui is the event being handled (may be NULL). */
extern Ev *ui;
extern int ui_mx, ui_my;
int over(int x, int y, int w, int h);
int hit(int x, int y, int w, int h);
int button(int x, int y, const char *label, int fg, int bg);

typedef struct Job { volatile int state, code; char *argv[14]; char out[65536]; } Job;
enum { JOB_IDLE, JOB_RUNNING, JOB_DONE };
void job_start(Job *j, const char *const *argv);
int run_wait(const char *const *argv, char *out, int cap);  /* exit code, output captured */
void launch(const char *cmd);                               /* start and forget */
char *data_path(const char *name, char *buf, int cap);
