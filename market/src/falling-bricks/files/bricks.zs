// Falling Bricks. Left, Right: move. Up: turn. Down: faster. Space: drop. P: pause.
LIST shapes = [["....", "####"], ["##", "##"], [".#.", "###"], ["..#", "###"], ["#..", "###"], [".##", "##."], ["##.", ".##"]];
LIST colours = [LCYAN, YELLOW, LPURPLE, LRED, LBLUE, LGREEN, RED];
STR file = "~/.config/ziggurat/bricks-best"; INT best = 0;
TRY { best = INT(READ(file)); } CATCH { }
LIST grid = []; INT score = 0; INT rows = 0; INT over = FALSE; INT pause = FALSE;
LIST piece = []; INT kind = 0; INT px = 0; INT py = 0; INT next = RAND(7); INT fall = 0; INT side = 0;

FUNC fits(p, x, y) {
    FOR j = 0 TO LEN(p) - 1 { FOR i = 0 TO LEN(p[j]) - 1 { IF p[j][i] == "#" {
        IF x + i < 0 OR x + i > 9 OR y + j > 17 { RETURN FALSE; }
        IF y + j >= 0 { IF grid[y + j][x + i] >= 0 { RETURN FALSE; } }
    } } }
    RETURN TRUE;
}
FUNC turned(p) {
    LIST q = [];
    FOR i = 0 TO LEN(p[0]) - 1 { STR s = ""; FOR j = LEN(p) - 1 TO 0 STEP -1 { s += p[j][i]; } PUSH(q, s); }
    RETURN q;
}
FUNC new_piece() {
    kind = next; next = RAND(7); piece = shapes[kind]; px = 5 - DIV(LEN(piece[0]) + 1, 2); py = -1; fall = CLOCK() + 500;
    IF NOT fits(piece, px, py) { over = TRUE; TUNE("E4 D4 C4 A3:2", 120); IF score > best { best = score; WRITE(file, STR(best)); } }
}
FUNC start() { grid = []; REPEAT 18 { PUSH(grid, FILL(10, -1)); } score = 0; rows = 0; over = FALSE; new_piece(); }
FUNC land() {
    FOR j = 0 TO LEN(piece) - 1 { FOR i = 0 TO LEN(piece[j]) - 1 { IF piece[j][i] == "#" AND py + j >= 0 { grid[py + j][px + i] = colours[kind]; } } }
    INT full = 0;
    FOR y = 0 TO 17 { IF FIND(grid[y], -1) < 0 { REMOVE(grid, y); INSERT(grid, 0, FILL(10, -1)); full++; } }
    IF full { rows += full; score += [0, 100, 300, 500, 800][full]; TUNE("C5 E5 G5 C6", 50); } ELSE { BEEP(130, 40); score += 5; }
    new_piece();
}
FUNC block(x, y, c) { RECT(x, y, 9, 9, c); RECT(x, y, 9, 1, WHITE); RECT(x, y, 1, 9, WHITE); RECT(x + 1, y + 8, 8, 1, BLACK); }

WINDOW(164, 182, "Bricks"); start();
WHILE OPENED() {
    STR k = KEY(); INT now = CLOCK();
    IF over { IF k == "SPACE" OR k == "ENTER" { start(); } }
    ELSE IF k == "P" { pause = NOT pause; }
    ELSE IF NOT pause {
        IF k == "UP" { LIST t = turned(piece); FOR d IN [0, -1, 1, -2, 2] { IF fits(t, px + d, py) { piece = t; px += d; BEEP(500, 15); BREAK; } } }
        IF k == "SPACE" { WHILE fits(piece, px, py + 1) { py++; score++; } land(); }
        INT d = KEYDOWN("RIGHT") - KEYDOWN("LEFT");
        IF d == 0 { side = 0; } ELSE IF now > side { IF fits(piece, px + d, py) { px += d; } side = now + (side ? 60 : 170); }
        IF now > fall { IF fits(piece, px, py + 1) { py++; } ELSE { land(); } fall = now + (KEYDOWN("DOWN") ? 40 : MAX(80, 520 - DIV(rows, 10) * 50)); }
        IF KEYDOWN("DOWN") AND fall > now + 40 { fall = now + 40; }
    }
    CLS(BLACK); RECT(0, 0, 164, 182, BROWN); FOR y = 0 TO 22 { LINE(0, y * 8, 164, y * 8, BLACK); FOR x = (y % 2) * 8 TO 164 STEP 16 { LINE(x, y * 8, x, y * 8 + 8, BLACK); } }
    RECT(4, 1, 100, 180, BLACK);
    FOR y = 0 TO 17 { FOR x = 0 TO 9 { IF grid[y][x] >= 0 { block(4 + x * 10, 1 + y * 10, grid[y][x]); } } }
    INT gy = py; WHILE NOT over AND fits(piece, px, gy + 1) { gy++; }
    FOR j = 0 TO LEN(piece) - 1 { FOR i = 0 TO LEN(piece[j]) - 1 { IF piece[j][i] == "#" { FRAME(4 + (px + i) * 10, 1 + (gy + j) * 10, 9, 9, DGRAY); IF py + j >= 0 { block(4 + (px + i) * 10, 1 + (py + j) * 10, colours[kind]); } } } }
    RECT(110, 6, 48, 34, BLACK); LIST n = shapes[next]; FOR j = 0 TO LEN(n) - 1 { FOR i = 0 TO LEN(n[j]) - 1 { IF n[j][i] == "#" { block(114 + i * 10, 14 + j * 10, colours[next]); } } }
    RECT(110, 48, 48, 74, BLACK); TEXT(114, 52, "Score", LGRAY); TEXT(114, 62, score, WHITE); TEXT(114, 76, "Rows", LGRAY); TEXT(114, 86, rows, WHITE); TEXT(114, 100, "Best", LGRAY); TEXT(114, 110, best, YELLOW);
    IF over OR pause { RECT(8, 78, 92, 26, BLUE); FRAME(8, 78, 92, 26, WHITE); TEXT(14, 82, pause ? "  Paused" : "Game over", YELLOW); TEXT(14, 93, pause ? "  Press P" : "Space: new", WHITE); }
    SHOW();
}
