/* Abacus: calculator, scientific functions and graphs. The same sums also work in the terminal: calc 2*(3+4) */
#include "z16.h"
#include <ctype.h>
#include <math.h>
#include <X11/Xutil.h>

static const char *P;           /* what is left to read */
static int bad, pure_pct, degrees;
static double X_, last_answer;

static double in_angle(double v) { return degrees ? v * M_PI / 180 : v; }
static double out_angle(double v) { return degrees ? v * 180 / M_PI : v; }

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
    else if (word("cbrt")) v = cbrt(atom());
    else if (word("asin")) v = out_angle(asin(atom()));
    else if (word("acos")) v = out_angle(acos(atom()));
    else if (word("atan")) v = out_angle(atan(atom()));
    else if (word("sinh")) v = sinh(atom());
    else if (word("cosh")) v = cosh(atom());
    else if (word("tanh")) v = tanh(atom());
    else if (word("sin")) v = sin(in_angle(atom()));
    else if (word("cos")) v = cos(in_angle(atom()));
    else if (word("tan")) { double a = in_angle(atom()); v = fabs(cos(a)) < 1e-15 ? NAN : tan(a); }
    else if (word("exp")) v = exp(atom());
    else if (word("round")) v = round(atom());
    else if (word("floor")) v = floor(atom());
    else if (word("ceil")) v = ceil(atom());
    else if (word("ans")) v = last_answer;
    else if (P[0] == '0' && (P[1] == 'x' || P[1] == 'b') && isxdigit((unsigned char)P[2])) { char *e; v = strtoull(P + 2, &e, P[1] == 'x' ? 16 : 2); P = e; }
    else if (*P == 'x' && !isalpha((unsigned char)P[1])) { P++; v = X_; }
    else if (word("ln")) v = log(atom());
    else if (word("log")) v = log10(atom());
    else if (word("abs")) v = fabs(atom());
    else if (word("π") || word("pi")) v = M_PI;
    else if (*P == 'e' && !isalpha((unsigned char)P[1])) { P++; v = M_E; }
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
    for (ws(); *P == '%' || *P == '!' || !strncmp(P, "²", 2); ws()) {
        if (*P == '%') { P++; v /= 100; pure_pct = 1; }
        else if (*P == '!') { P++; if (v < 0 || v != floor(v) || v > 170) v = NAN; else { double f = 1; for (int i = 2; i <= v; i++) f *= i; v = f; } }
        else { P += 2; v *= v; }
    }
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
        } else if (word("mod")) { double d = signed_power(); if (d == 0) bad = 2; else { v = fmod(v, d); if (v && (v < 0) != (d < 0)) v += d; } pure_pct = 0; }
        else if (*P == '(' || !strncmp(P, "√", 3) || !strncmp(P, "π", 2) || (isalpha((unsigned char)*P) && strncmp(P, "mod", 3))) { v *= signed_power(); pure_pct = 0; }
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
        last_answer = v;
    }
    return !bad && isfinite(v);
}

int calc_main(int argc, char **argv) {
    char in[256] = "", out[64] = "", past[3][320] = { "", "", "" };
    if (argc > 1) {
        degrees = conf_int("calc-degrees", 1);
        for (int i = 1; i < argc; i++) { strncat(in, argv[i], sizeof in - strlen(in) - 2); strcat(in, " "); }
        int ok = solve(in, out, sizeof out);
        puts(out);
        return !ok;
    }
    static const char *const names[] = { "Simple", "Science", "Graph", NULL };
    static const char *const keys[5][5] = { { "C", "(", ")", "%", "←" }, { "7", "8", "9", "/", "√" }, { "4", "5", "6", "*", "^" }, { "1", "2", "3", "-", "π" }, { "0", ".", "=", "+", "ans" } };
    static const char *const more[5][4] = { { "sin", "cos", "tan", "DEG" }, { "asin", "acos", "atan", "e" }, { "ln", "log", "exp", "!" }, { "x²", "1/x", "abs", "mod" }, { "cbrt", "sinh", "cosh", "HEX" } };
    int tab = conf_int("calc-tab", 0), done = 0, wide[3] = { 184, 344, 344 };
    enum { H = 214 };
    if (tab < 0 || tab > 2) tab = 0;
    degrees = conf_int("calc-degrees", 1);
    Win *v = z_app("calc", "Abacus", "abacus", wide[tab], H, Z_FIXED);
    long flash_until = 0;
    const char *flash = NULL;
    Field f;
    double gx = 0, gy = 0, per = .1;                    /* graph: middle, and how much one pixel is */
    int pan = 0, lx = 0, ly = 0;
    field_set(&f, "sin(x)*2");
    Ev e = { .type = EV_TICK };
    for (;;) {
        const char *press = NULL;
        int W = v->w, was = tab;
        zg = v;
        ui = &e;
        rect(0, 0, W, H, WHITE);
        tab = tabs(4, 3, names, tab);
        if (tab != was) {
            char b[8];
            sprintf(b, "%d", tab);
            conf_set("calc-tab", b);
            XSizeHints sh = { .flags = PMinSize | PMaxSize, .min_width = wide[tab] * zscale, .max_width = wide[tab] * zscale, .min_height = H * zscale, .max_height = H * zscale };
            XSetWMNormalHints(zd, v->id, &sh);
            XResizeWindow(zd, v->id, wide[tab] * zscale, H * zscale);
        }
        if (tab == 2) {
            enum { GX = 4, GY = 36, GW = 336, GH = 164 };
            int keep_deg = degrees;
            text(6, 22, "y =", BLUE, CLEAR);
            if (e.type == EV_KEY) { if (e.key == XK_Escape) return 0; if (e.key == XK_plus && CTRL(&e)) per /= 1.5; else if (e.key == XK_minus && CTRL(&e)) per *= 1.5; else field_key(&f, &e); }
            field_draw(&f, 34, 19, W - 130, 1, 0);
            if (button(W - 92, 19, "-", WHITE, DGRAY)) per *= 1.5;
            if (button(W - 70, 19, "+", WHITE, DGRAY)) per /= 1.5;
            if (button(W - 48, 19, "0,0", WHITE, DGRAY)) { gx = gy = 0; per = .1; }
            if (e.type == EV_WHEEL) per *= e.button > 0 ? .8 : 1.25;
            if (e.type == EV_DOWN && over(GX, GY, GW, GH)) { pan = 1; lx = e.x; ly = e.y; }
            if (e.type == EV_UP) pan = 0;
            if (e.type == EV_MOVE && pan) { gx += (lx - e.x) * per; gy += (e.y - ly) * per; lx = e.x; ly = e.y; }
            rect(GX, GY, GW, GH, PIC(BLACK));
            double step = pow(10, ceil(log10(per * 24)));
            if (step / 5 > per * 24) step /= 5; else if (step / 2 > per * 24) step /= 2;
            char b[40];
            for (double g = ceil((gx - GW / 2 * per) / step) * step; g < gx + GW / 2 * per; g += step) { int x = GX + GW / 2 + (g - gx) / per; for (int y = GY; y < GY + GH; y += 2) pset(x, y, PIC(fabs(g) < step / 2 ? WHITE : DGRAY)); snprintf(b, sizeof b, "%.3g", fabs(g) < step / 2 ? 0 : g); if (x < GX + GW - 30) text(x + 2, GY + GH - 9, b, PIC(DGRAY), CLEAR); }
            for (double g = ceil((gy - GH / 2 * per) / step) * step; g < gy + GH / 2 * per; g += step) { int y = GY + GH / 2 - (g - gy) / per; for (int x = GX; x < GX + GW; x += 2) pset(x, y, PIC(fabs(g) < step / 2 ? WHITE : DGRAY)); snprintf(b, sizeof b, "%.3g", g); if (fabs(g) >= step / 2 && y > GY + 8 && y < GY + GH - 14) text(GX + 2, y - 9, b, PIC(DGRAY), CLEAR); }
            double prev = NAN, val = NAN;
            char o[64];
            int ok = 1;
            degrees = 0;                                /* graphs count angles in radians */
            for (int i = 0; i < GW * 2; i++) {
                X_ = gx + (i / 2.0 - GW / 2) * per;
                P = f.s;
                bad = pure_pct = 0;
                double y = sum();
                ws();
                if (*P || bad == 1) { ok = 0; break; }
                double py = GH / 2 - (y - gy) / per;
                if (bad || !isfinite(y)) py = NAN;
                if (isfinite(py) && isfinite(prev) && fabs(py - prev) < GH * 2) { int y0 = py < prev ? py : prev, y1 = py < prev ? prev : py; for (int q = y0 < 0 ? 0 : y0; q <= y1 && q < GH; q++) pset(GX + i / 2, GY + q, PIC(LGREEN)); }
                prev = py;
                if (ui_mx - GX == i / 2) val = y;
            }
            degrees = keep_deg;
            (void)o;
            if (!ok) text(GX + 6, GY + 6, f.s[0] ? "I can't read that yet. Try x^2/4-3" : "Type something with x in it.", PIC(LRED), CLEAR);
            if (over(GX, GY, GW, GH) && ok) { for (int q = 0; q < GH; q += 3) pset(ui_mx, GY + q, PIC(YELLOW)); textf(6, H - 11, BLUE, "x = %.4g   y = %.6g", gx + (ui_mx - GX - GW / 2) * per, val); }
            else text(6, H - 11, "Wheel: zoom. Drag: move around.", DGRAY, CLEAR);
        } else {
            int kx = tab ? W - 180 : 4;
            rect(6, 19, W - 12, 66, PIC(BLACK));
            int fit = (W - 24) / 8;
            for (int i = 0; i < 3; i++) { int l = ulen(past[i]); textn(W - 12 - (l > fit ? fit : l) * 8, 23 + i * 10, past[i], fit, PIC(GREEN), CLEAR); if (hit(6, 22 + i * 10, W - 12, 10) && past[i][0]) { snprintf(in, sizeof in, "%s", past[i]); char *q = strstr(in, " ="); if (q) *q = 0; done = 0; } }
            const char *shown = in[0] ? in : done ? out : "0";
            char hex[80];
            if (done && !in[0] && tab == 1 && conf_int("calc-hex", 0) && last_answer == floor(last_answer) && fabs(last_answer) < 1e15) { snprintf(hex, sizeof hex, "0x%llX", (unsigned long long)(long long)last_answer); shown = hex; }
            int n = ulen(shown), k = n > fit / 2 ? 1 : 2;
            while (ulen(shown) > fit) { shown++; while ((*shown & 0xC0) == 0x80) shown++; }
            n = ulen(shown);
            bigtext(W - 12 - n * 8 * k, k == 2 ? 61 : 69, shown, PIC(done && !in[0] ? YELLOW : LGREEN), k);
            for (int r = 0; r < 5; r++) {
                for (int c = 0; c < 5; c++) {
                    const char *t = keys[r][c];
                    int x = kx + 2 + c * 35, y = 91 + r * 24, digit = isdigit((unsigned char)*t) || *t == '.';
                    int bg = *t == '=' ? GREEN : *t == 'C' || !strcmp(t, "←") ? RED : digit ? BLUE : PURPLE, hot = over(x, y, 32, 20) || (flash == t && z_ms() < flash_until);
                    rect(x + 1, y + 1, 32, 20, LGRAY);
                    rect(x, y, 32, 20, hot ? HBG : bg);
                    text(x + (32 - ulen(t) * 8) / 2, y + 6, t, hot ? HFG : WHITE, CLEAR);
                    if (hit(x, y, 32, 20)) press = t;
                }
                for (int c = 0; c < 4 && tab; c++) {
                    const char *t = more[r][c];
                    int x = 6 + c * 40, y = 91 + r * 24, mode = !strcmp(t, "DEG") || !strcmp(t, "HEX"), on = !strcmp(t, "HEX") && conf_int("calc-hex", 0);
                    if (!strcmp(t, "DEG") && !degrees) t = "RAD";
                    int hot = over(x, y, 37, 20);
                    rect(x + 1, y + 1, 37, 20, LGRAY);
                    rect(x, y, 37, 20, hot ? HBG : on ? RED : mode ? DGRAY : CYAN);
                    text(x + (37 - ulen(t) * 8) / 2, y + 6, t, hot ? HFG : WHITE, CLEAR);
                    if (hit(x, y, 37, 20)) {
                        if (r == 0 && c == 3) { degrees = !degrees; conf_set("calc-degrees", degrees ? "1" : "0"); }
                        else if (r == 4 && c == 3) conf_set("calc-hex", on ? "0" : "1");
                        else press = more[r][c];
                    }
                }
            }
        }
        z_present(v);
        if (e.type == EV_CLOSE) return 0;
        if (e.type == EV_KEY && tab < 2) {
            static char one[2];
            if (e.key == XK_Escape) { if (!in[0] && !done) return 0; press = "C"; }
            else if (e.key == XK_Return || e.ch == '=') press = "=";
            else if (e.key == XK_BackSpace) press = "←";
            else if (e.key == XK_Delete) press = "C";
            else if (e.ch == ',') press = ".";
            else if (e.ch && strchr("0123456789.+-*/%^()!", e.ch)) { one[0] = e.ch; press = one; }
            else if (e.ch >= 'a' && e.ch <= 'z' && !CTRL(&e)) { one[0] = e.ch; press = one; }
        }
        if (press) {
            for (int r = 0; r < 5; r++) for (int c = 0; c < 5; c++) if (!strcmp(keys[r][c], press)) flash = keys[r][c];
            flash_until = z_ms() + 120;
            int l = strlen(in);
            char add[12];
            snprintf(add, sizeof add, "%s", press);
            if (!strcmp(press, "x²")) strcpy(add, "²"); else if (!strcmp(press, "1/x")) strcpy(add, "^-1"); else if (strlen(press) > 2 && isalpha((unsigned char)*press) && strcmp(press, "ans") && strcmp(press, "mod")) strcat(add, "(");
            if (*press == 'C') { in[0] = out[0] = 0; done = 0; }
            else if (!strcmp(press, "←")) { while (l && (in[--l] & 0xC0) == 0x80) {} in[l] = 0; done = 0; }
            else if (*press == '=') {
                if (in[0]) {
                    int ok = solve(in, out, sizeof out);
                    memmove(past[0], past[1], sizeof past[0] * 2);
                    snprintf(past[2], sizeof past[2], ok ? "%s = %s" : "%s =", in, out);
                    done = ok ? 1 : 2;
                    in[0] = 0;
                }
            } else {
                if (done == 1 && !in[0] && (strchr("+-*/%^!", *press) || !strcmp(press, "ans") || !strcmp(press, "x²") || !strcmp(press, "1/x") || !strcmp(press, "mod"))) strcpy(in, out);
                if (!(done && !strcmp(press, "ans") && in[0]) && strlen(in) < sizeof in - 14) strcat(in, add);
                done = 0;
            }
            e.type = EV_TICK;
            continue;
        }
        if (e.type == EV_DOWN || e.type == EV_KEY || e.type == EV_WHEEL) { e.type = EV_TICK; continue; }
        ui = NULL;
        z_next(flash_until > z_ms() ? 60 : 1000, &e);
    }
}
