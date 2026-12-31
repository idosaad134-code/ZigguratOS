/* Hebrew and Arabic run from right to left, and numbers and English words inside them still from left to right. This works out
 * where every letter stands. It's a small version of the Unicode rules (UAX 9), good for notes, names and messages. */
#include "bidi.h"
#include <string.h>

int rtl(unsigned c) { return (c >= 0x590 && c < 0x700) || (c >= 0xFB1D && c < 0xFE00) || (c >= 0xFE70 && c < 0xFEFF); }

/* In text that runs the other way, a bracket that opens has to look the other way too. */
unsigned mirror(unsigned c) {
    static const unsigned pair[] = { '(', ')', '[', ']', '{', '}', '<', '>', 0xAB, 0xBB, 0x2039, 0x203A, 0x2264, 0x2265 };
    for (unsigned i = 0; i < sizeof pair / sizeof *pair; i++) if (pair[i] == c) return pair[i ^ 1];
    return c;
}

enum { LEFT, RIGHT, DIGIT, NONE };
static int sort_of(unsigned c) {
    if (rtl(c)) return RIGHT;
    if (c >= '0' && c <= '9') return DIGIT;
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0xC0 && c < 0x2000 && c != 0xD7 && c != 0xF7) || c >= 0x3041 ? LEFT : NONE;
}

int bidi_dir(const unsigned *c, int n) {
    for (int i = 0; i < n; i++) { int t = sort_of(c[i]); if (t == LEFT || t == RIGHT) return t == RIGHT; }
    return -1;
}

void bidi(const unsigned *c, int n, int dir, short *at, uint8_t *lev) {
    static uint8_t t[BIDI_MAX];
    static short v[BIDI_MAX];
    int any = dir;
    for (int i = 0; i < n; i++) { t[i] = sort_of(c[i]); any |= t[i] == RIGHT; }
    if (!any) { for (int i = 0; i < n; i++) { at[i] = i; lev[i] = 0; } return; }

    /* 3.14 and 12:30 are one number, and so are 50% and $5 */
    for (int i = 1; i < n - 1; i++) if (t[i] == NONE && t[i - 1] == DIGIT && t[i + 1] == DIGIT && c[i] < 128 && strchr("+-.,:/", c[i])) t[i] = DIGIT;
    for (int i = 0; i < n; i++) if (t[i] == NONE && c[i] && (c[i] == 0x20AA || c[i] == 0x20AC || (c[i] < 128 && strchr("#$%", c[i])))) {
        int j = i;
        while (j < n && t[j] == NONE && (c[j] == 0x20AA || c[j] == 0x20AC || (c[j] < 128 && strchr("#$%", c[j])))) j++;
        if ((i && t[i - 1] == DIGIT) || (j < n && t[j] == DIGIT)) for (int k = i; k < j; k++) t[k] = DIGIT;
        i = j - 1;
    }
    /* a number after an English word belongs to it */
    for (int i = 0, last = dir ? RIGHT : LEFT; i < n; i++) { if (t[i] == LEFT || t[i] == RIGHT) last = t[i]; else if (t[i] == DIGIT && last == LEFT) t[i] = LEFT; }
    /* spaces and signs between two of the same kind join them, all others follow the line */
    for (int i = 0; i < n; ) {
        if (t[i] != NONE) { i++; continue; }
        int j = i, line = dir ? RIGHT : LEFT;
        while (j < n && t[j] == NONE) j++;
        int a = !i ? line : t[i - 1] == LEFT ? LEFT : RIGHT, b = j == n ? line : t[j] == LEFT ? LEFT : RIGHT;
        while (i < j) t[i++] = a == b ? a : line;
    }
    for (int i = 0; i < n; i++) { lev[i] = t[i] == RIGHT ? 1 : dir || t[i] == DIGIT ? 2 : 0; v[i] = i; }
    for (int i = n; i-- > 0 && c[i] == ' '; ) lev[i] = dir;

    for (int k = 2; k > 0; k--)                     /* turn the inner pieces round first, then the outer ones */
        for (int i = 0; i < n; i++) {
            int j = i;
            while (j < n && lev[v[j]] >= k) j++;
            for (int a = i, b = j - 1; a < b; a++, b--) { short w = v[a]; v[a] = v[b]; v[b] = w; }
            if (j > i) i = j;
        }
    for (int i = 0; i < n; i++) at[v[i]] = i;
}

int bidi_edge(const short *at, const uint8_t *lev, int n, int j) {
    if (!n) return 0;
    return j < n ? at[j] + (lev[j] & 1) : at[n - 1] + !(lev[n - 1] & 1);
}
