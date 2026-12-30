/* Calculator. The same sums also work in the terminal: calc 2*(3+4) */
#include "z16.h"
#include <ctype.h>
#include <math.h>

static const char *P;           /* what is left to read */
static int bad, pure_pct;

static double sum(void);

static void ws(void) { while (*P == ' ') P++; }

static int word(const char *w) {
    int n = strlen(w);
    if (strncmp(P, w, n)) return 0;
    P += n;
    return 1;
}

static double atom(void) {
    ws();
    double v = 0;
    if (*P == '(') {
        P++;
        v = sum();
        ws();
        if (*P == ')') P++;
        else if (*P) bad = 1;
    } else if (word("√") || word("sqrt")) v = sqrt(atom());
    else if (word("sin")) v = sin(atom());
    else if (word("cos")) v = cos(atom());
    else if (word("tan")) v = tan(atom());
    else if (word("ln")) v = log(atom());
    else if (word("log")) v = log10(atom());
    else if (word("abs")) v = fabs(atom());
    else if (word("π") || word("pi")) v = M_PI;
    else if (isdigit((unsigned char)*P) || *P == '.') {
        char *end;
        v = strtod(P, &end);
        if (end == P) { bad = 1; P++; }
        else P = end;
    } else bad = 1;
    return v;
}

static double signed_power(void);

static double power(void) {
    double v = atom();
    pure_pct = 0;
    for (ws(); *P == '%'; ws()) { P++; v /= 100; pure_pct = 1; }
    if (*P == '^') { P++; v = pow(v, signed_power()); pure_pct = 0; }
    return v;
}

static double signed_power(void) {
    ws();
    if (*P == '-') { P++; return -signed_power(); }
    if (*P == '+') P++;
    return power();
}

static double product(void) {
    double v = signed_power();
    for (;;) {
        ws();
        if (*P == '*' || word("×")) { if (*P == '*') P++; v *= signed_power(); pure_pct = 0; }
        else if (*P == '/' || word("÷")) {
            if (*P == '/') P++;
            double d = signed_power();
            if (d == 0) bad = 2;
            v /= d;
            pure_pct = 0;
        } else if (*P == '(' || !strncmp(P, "√", 3) || !strncmp(P, "π", 2)) { v *= signed_power(); pure_pct = 0; }
        else return v;
    }
}

static double sum(void) {
    double v = product();
    for (;;) {
        ws();
        char op = *P;
        if (op != '+' && op != '-') return v;
        P++;
        double b = product();
        if (pure_pct) b *= v;               /* 200 + 10% means 220 */
        v = op == '+' ? v + b : v - b;
        pure_pct = 0;
    }
}

static int solve(const char *s, char *out, int cap) {
    P = s;
    bad = pure_pct = 0;
    double v = sum();
    ws();
    if (*P) bad = bad ? bad : 1;
    if (bad == 2) snprintf(out, cap, "Can't divide by 0");
    else if (bad) snprintf(out, cap, "Check the sum");
    else if (!isfinite(v)) snprintf(out, cap, "No answer");
    else {
        if (fabs(v) < 1e-13) v = 0;
        snprintf(out, cap, "%.12g", v);
    }
    return !bad && isfinite(v);
}

int calc_main(int argc, char **argv) {
    char in[256] = "", out[64] = "", past[3][320] = { "", "", "" };
    if (argc > 1) {
        for (int i = 1; i < argc; i++) { strncat(in, argv[i], sizeof in - strlen(in) - 2); strcat(in, " "); }
        int ok = solve(in, out, sizeof out);
        puts(out);
        return !ok;
    }
    z_init();
    enum { W = 184, H = 196 };
    Win *v = z_open("calc", "Calculator", -1, -1, W, H, Z_FIXED);
    z_icon(v, "calc");
    XMapWindow(zd, v->id);
    static const char *keys[6][5] = {
        { "C", "(", ")", "%", "←" }, { "7", "8", "9", "/", "√" }, { "4", "5", "6", "*", "^" },
        { "1", "2", "3", "-", "π" }, { "0", ".", "=", "+", "ans" } };
    int done = 0;
    long flash_until = 0;
    const char *flash = NULL;
    Ev e = { .type = EV_TICK };
    for (;;) {
        const char *press = NULL;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        rect(6, 6, W - 12, 66, BLACK);
        for (int i = 0; i < 3; i++) textn(W - 12 - (ulen(past[i]) > 20 ? 20 : ulen(past[i])) * 8, 10 + i * 10, past[i], 20, GREEN, CLEAR);
        const char *shown = in[0] ? in : done ? out : "0";
        int n = ulen(shown), k = n > 20 ? 1 : n > 10 ? 1 : 2;
        while (ulen(shown) > 20) { shown++; while ((*shown & 0xC0) == 0x80) shown++; }
        n = ulen(shown);
        bigtext(W - 12 - n * 8 * k, k == 2 ? 48 : 56, shown, done && !in[0] ? YELLOW : LGREEN, k);
        for (int r = 0; r < 5; r++)
            for (int c = 0; c < 5; c++) {
                const char *t = keys[r][c];
                int x = 6 + c * 35, y = 78 + r * 23, digit = isdigit((unsigned char)*t) || *t == '.';
                int bg = *t == '=' ? GREEN : *t == 'C' || !strcmp(t, "←") ? RED : digit ? BLUE : PURPLE;
                int hot = over(x, y, 32, 20) || (flash == t && z_ms() < flash_until);
                rect(x + 1, y + 1, 32, 20, LGRAY);
                rect(x, y, 32, 20, hot ? YELLOW : bg);
                text(x + (32 - ulen(t) * 8) / 2, y + 6, t, hot ? RED : WHITE, CLEAR);
                if (hit(x, y, 32, 20)) press = t;
            }
        z_present(v);
        if (e.type == EV_CLOSE) return 0;
        if (e.type == EV_KEY) {
            static char one[2];
            if (e.key == XK_Escape) { if (!in[0] && !done) return 0; press = "C"; }
            else if (e.key == XK_Return || e.ch == '=') press = "=";
            else if (e.key == XK_BackSpace) press = "←";
            else if (e.key == XK_Delete) press = "C";
            else if (e.ch == ',') press = ".";
            else if (e.ch == 'x' || e.ch == 'X') press = "*";
            else if (e.ch == 'p') press = "π";
            else if (e.ch == 'r') press = "√";
            else if (e.ch && strchr("0123456789.+-*/%^()", e.ch)) { one[0] = e.ch; press = one; }
        }
        if (press) {
            for (int r = 0; r < 5; r++) for (int c = 0; c < 5; c++) if (!strcmp(keys[r][c], press)) flash = keys[r][c];
            flash_until = z_ms() + 120;
            int l = strlen(in);
            if (*press == 'C') { in[0] = out[0] = 0; done = 0; }
            else if (!strcmp(press, "←")) { while (l && (in[--l] & 0xC0) == 0x80) {} in[l] = 0; done = 0; }
            else if (*press == '=') {
                if (in[0]) {
                    int ok = solve(in, out, sizeof out);
                    memmove(past[0], past[1], sizeof past[0] * 2);
                    snprintf(past[2], sizeof past[2], "%s =", in);
                    done = 1;
                    in[0] = 0;
                    if (!ok) done = 2;
                }
            } else {
                if (done == 1 && !in[0] && (strchr("+-*/%^", *press) || !strcmp(press, "ans"))) strcpy(in, out);
                done = 0;
                if (strcmp(press, "ans") && strlen(in) < sizeof in - 8) strcat(in, press);
            }
            ui = NULL;
            e.type = EV_TICK;
            continue;
        }
        z_next(flash_until > z_ms() ? 60 : 1000, &e);
    }
}
