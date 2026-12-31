// Twice. The arrow keys push all tablets. Two equal ones become one that is worth twice as much.
LIST g = []; INT score = 0; INT best = 0; INT over = FALSE; INT won = FALSE; STR file = "~/.config/ziggurat/twice-best";
TRY { best = INT(READ(file)); } CATCH { }
FUNC drop_one() { LIST free = []; FOR i = 0 TO 15 { IF g[i] == 0 { PUSH(free, i); } } IF LEN(free) { g[PICK(free)] = RAND(10) ? 2 : 4; } }
FUNC start() { g = FILL(16, 0); score = 0; over = FALSE; won = FALSE; drop_one(); drop_one(); }
FUNC line(n, dir) { LIST r = []; FOR i = 0 TO 3 { PUSH(r, dir == "LEFT" ? n * 4 + i : dir == "RIGHT" ? n * 4 + 3 - i : dir == "UP" ? i * 4 + n : (3 - i) * 4 + n); } RETURN r; }
FUNC push_all(dir, really) {
    INT moved = FALSE;
    FOR n = 0 TO 3 {
        LIST at = line(n, dir); LIST v = []; LIST r = [];
        FOR k IN at { IF g[k] { PUSH(v, g[k]); } }
        INT i = 0;
        WHILE i < LEN(v) { IF i + 1 < LEN(v) { IF v[i] == v[i + 1] { PUSH(r, v[i] * 2); IF really { score += v[i] * 2; IF v[i] == 1024 { won = TRUE; } } i += 2; CONTINUE; } } PUSH(r, v[i]); i++; }
        WHILE LEN(r) < 4 { PUSH(r, 0); }
        FOR i = 0 TO 3 { IF g[at[i]] != r[i] { moved = TRUE; IF really { g[at[i]] = r[i]; } } }
    }
    RETURN moved;
}
MAP back = {}; LIST tint = [LGRAY, WHITE, YELLOW, BROWN, LRED, RED, LPURPLE, PURPLE, LBLUE, BLUE, LCYAN, GREEN, LGREEN]; start();
WINDOW(148, 172, "Twice");
WHILE OPENED() {
    STR k = KEY();
    IF over { IF k == "SPACE" OR k == "ENTER" OR CLICKED() { start(); } }
    ELSE IF HAS(["LEFT", "RIGHT", "UP", "DOWN"], k) {
        INT was = score;
        IF push_all(k, TRUE) {
            drop_one(); BEEP(score > was ? 660 : 330, 25);
            IF score > best { best = score; WRITE(file, STR(best)); }
            over = NOT (push_all("LEFT", FALSE) OR push_all("RIGHT", FALSE) OR push_all("UP", FALSE) OR push_all("DOWN", FALSE));
            IF over { TUNE("E4 C4 A3:2", 140); }
        }
    }
    CLS(BROWN); TEXT(5, 5, "Score " + score, WHITE); TEXT(5, 15, "Best  " + best, YELLOW);
    FOR i = 0 TO 15 {
        INT x = 4 + i % 4 * 36; INT y = 28 + DIV(i, 4) * 36; INT v = g[i]; INT t = 0; INT q = v; WHILE q > 1 { q = DIV(q, 2); t++; }
        RECT(x + 1, y + 1, 32, 32, BLACK); RECT(x, y, 32, 32, tint[MIN(t, 12)]);
        IF v { STR s = STR(v); INT z = LEN(s) < 3 ? 2 : 1; TEXT(x + 16 - LEN(s) * 4 * z, y + 16 - 4 * z, s, HAS([1, 2, 10, 12, 4], t) ? BLACK : WHITE, z); }
    }
    IF over { RECT(16, 82, 116, 28, BLUE); FRAME(16, 82, 116, 28, WHITE); TEXT(24, 87, won ? "2048! Well done" : "No more moves", YELLOW); TEXT(24, 98, "Space: again", WHITE); }
    SHOW();
}
