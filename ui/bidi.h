/* Where letters stand when a line has text that runs from right to left. */
#include <stdint.h>
enum { BIDI_MAX = 4096 };
int rtl(unsigned c);
unsigned mirror(unsigned c);
int bidi_dir(const unsigned *c, int n);                 /* the first letter decides: 1 from the right, 0 from the left, -1 no letters */
/* For n letters (at most BIDI_MAX): at[i] is the column of letter i, lev[i] is odd if it runs from right to left. */
void bidi(const unsigned *c, int n, int dir, short *at, uint8_t *lev);
/* The edge, counted in letters from the left, where the cursor stands in front of letter j. */
int bidi_edge(const short *at, const uint8_t *lev, int n, int j);
