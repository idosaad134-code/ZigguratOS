// Minefield. Left button: step. Right button: flag. The numbers count the mines next to a square.
INT W = 16; INT H = 11; INT MINES = 26; INT Z = 14;
LIST mine = []; LIST seen = []; LIST flag = []; INT state = 0; INT started = 0; INT taken = 0;
FUNC make() { mine = FILL(W * H, 0); seen = FILL(W * H, 0); flag = FILL(W * H, 0); state = 0; started = 0; }
FUNC near(x, y) { LIST r = []; FOR j = MAX(0, y - 1) TO MIN(H - 1, y + 1) { FOR i = MAX(0, x - 1) TO MIN(W - 1, x + 1) { IF i != x OR j != y { PUSH(r, j * W + i); } } } RETURN r; }
FUNC count(k, what) { INT n = 0; FOR q IN near(k % W, DIV(k, W)) { n += what[q]; } RETURN n; }
FUNC plant(first) { LIST safe = near(first % W, DIV(first, W)); PUSH(safe, first); INT left = MINES; WHILE left { INT k = RAND(W * H); IF NOT mine[k] AND NOT HAS(safe, k) { mine[k] = 1; left--; } } started = CLOCK(); }
FUNC step(k) {
    LIST todo = [k];
    WHILE LEN(todo) {
        INT q = POP(todo);
        IF seen[q] OR flag[q] CONTINUE;
        seen[q] = 1;
        IF mine[q] { state = 2; TUNE("C3 A2:3", 100); RETURN; }
        IF count(q, mine) == 0 { FOR p IN near(q % W, DIV(q, W)) { IF NOT seen[p] { PUSH(todo, p); } } }
    }
    IF SUM(seen) == W * H - MINES { state = 1; taken = CLOCK() - started; TUNE("C5 E5 G5 C6:2", 90); }
}
make(); WINDOW(W * Z, H * Z + 16, "Minefield");
LIST ink = [BLACK, BLUE, GREEN, RED, PURPLE, BROWN, CYAN, BLACK, DGRAY];
WHILE OPENED() {
    INT x = DIV(MOUSEX(), Z); INT y = DIV(MOUSEY() - 16, Z); INT k = y * W + x; INT left = CLICKED(1); INT right = CLICKED(3);
    IF (left OR right) AND (state OR MOUSEY() < 16) { make(); left = 0; right = 0; }
    IF MOUSEY() >= 16 AND x < W AND y < H {
        IF left AND NOT flag[k] {
            IF NOT started { plant(k); }
            IF seen[k] { IF count(k, flag) == count(k, mine) { FOR q IN near(x, y) { IF NOT flag[q] AND NOT seen[q] AND NOT state { step(q); } } } } ELSE { BEEP(400, 12); step(k); }
        }
        IF right AND NOT seen[k] { flag[k] = NOT flag[k]; BEEP(600, 12); }
    }
    CLS(LGRAY); RECT(0, 0, W * Z, 15, BLUE); TEXT(4, 4, "Mines " + (MINES - SUM(flag)), WHITE);
    INT secs = started ? DIV(state ? (state == 1 ? taken : 0) : CLOCK() - started, 1000) : 0;
    TEXT(84, 4, state == 1 ? "All found in " + secs + " s!" : state == 2 ? "Boom! Click: again" : PAD(secs, -3, "0"), YELLOW);
    FOR j = 0 TO H - 1 { FOR i = 0 TO W - 1 {
        INT q = j * W + i; INT u = i * Z; INT v = 16 + j * Z;
        IF seen[q] OR (state == 2 AND mine[q]) {
            RECT(u, v, Z - 1, Z - 1, mine[q] ? LRED : WHITE);
            IF mine[q] { DISC(u + 6, v + 6, 3, BLACK); LINE(u + 1, v + 6, u + 11, v + 6, BLACK); LINE(u + 6, v + 1, u + 6, v + 11, BLACK); PIXEL(u + 5, v + 5, WHITE); }
            ELSE { INT n = count(q, mine); IF n { TEXT(u + 3, v + 3, n, ink[n]); } }
        } ELSE {
            RECT(u, v, Z - 1, Z - 1, k == q AND MOUSEY() > 15 AND NOT state ? LCYAN : CYAN); RECT(u, v, Z - 1, 1, WHITE); RECT(u, v, 1, Z - 1, WHITE);
            IF flag[q] { RECT(u + 4, v + 2, 1, 9, BLACK); RECT(u + 5, v + 2, 5, 4, RED); RECT(u + 2, v + 10, 6, 1, BLACK); }
        }
    } }
    SHOW();
}
