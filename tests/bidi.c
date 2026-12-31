// Checks where letters stand in text from right to left. The lines of bidi.txt:  0 or 1 (starts on the right)|typed|seen from the left
// The third part was made with GNU FriBidi, the reference for these rules (without mirrored brackets).
#include "../ui/bidi.c"
#include <stdio.h>
#include <stdlib.h>

static int read8(const char *s, unsigned *c) {
    int n = 0;
    while (*s && *s != '\n') { unsigned u = (unsigned char)*s++; if (u >= 0xE0) { u = (u & 15) << 12 | (s[0] & 63) << 6 | (s[1] & 63); s += 2; } else if (u >= 0xC0) u = (u & 31) << 6 | (*s++ & 63); c[n++] = u; }
    return n;
}

int main(int argc, char **argv) {
    char line[1000];
    int bad = 0, all = 0;
    FILE *f = argc > 1 ? fopen(argv[1], "r") : NULL;
    while (f && fgets(line, sizeof line, f)) {
        char *typed = strchr(line, '|'), *seen = typed ? strchr(typed + 1, '|') : NULL;
        if (!seen) continue;
        *seen = 0;
        unsigned c[400], want[400];
        short at[400];
        uint8_t lev[400];
        int n = read8(typed + 1, c), m = read8(seen + 1, want), ok = n == m;
        bidi(c, n, atoi(line), at, lev);
        for (int i = 0; i < n && ok; i++) ok = want[at[i]] == c[i];
        all++;
        if (!ok) { bad++; printf("WRONG: %s\n", typed + 1); }
    }
    printf("%d of %d lines are right\n", all - bad, all);
    return bad || !all;
}
