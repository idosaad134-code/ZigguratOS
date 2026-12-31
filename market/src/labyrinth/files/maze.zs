// Labyrinth. Arrow keys walk. Find the gold gate. The lamp only lights what is close.
INT W = 25; INT H = 17; INT Z = 12; INT level = 1; LIST m = []; FLOAT x = 1; FLOAT y = 1; LIST jars = []; INT oil = 0; INT began = 0;
INT hero = SPRITE(["..0000..", ".066660.", ".0F66F0.", ".066660.", "..1111..", ".11EE11.", ".1.11.1.", "..1..1.."]);
FUNC dig() {
    m = []; REPEAT H { PUSH(m, FILL(W, 1)); }
    LIST path = [[1, 1]]; m[1][1] = 0;
    WHILE LEN(path) {
        LIST c = path[-1]; LIST ways = [];
        FOR d IN [[2, 0], [-2, 0], [0, 2], [0, -2]] { INT u = c[0] + d[0]; INT v = c[1] + d[1]; IF u > 0 AND v > 0 AND u < W - 1 AND v < H - 1 { IF m[v][u] { PUSH(ways, d); } } }
        IF LEN(ways) == 0 { POP(path); CONTINUE; }
        LIST d = PICK(ways); m[c[1] + d[1] / 2][c[0] + d[0] / 2] = 0; m[c[1] + d[1]][c[0] + d[0]] = 0; PUSH(path, [c[0] + d[0], c[1] + d[1]]);
    }
    REPEAT 12 { INT u = RAND(1, W - 2); INT v = RAND(1, H - 2); m[v][u] = 0; }
    x = 1; y = 1; jars = []; oil = 100; began = CLOCK();
    REPEAT 7 { INT u = RAND(0, DIV(W, 2) - 1) * 2 + 1; INT v = RAND(0, DIV(H, 2) - 1) * 2 + 1; PUSH(jars, [u, v]); }
}
FUNC open(u, v) { FOR a IN [0.2, 0.8] { FOR b IN [0.2, 0.8] { IF m[FLOOR(v + b)][FLOOR(u + a)] == 1 { RETURN FALSE; } } } RETURN TRUE; }
dig(); WINDOW(240, 150, "Labyrinth");
WHILE OPENED() {
    FLOAT s = 0.09; FLOAT dx = (KEYDOWN("RIGHT") - KEYDOWN("LEFT")) * s; FLOAT dy = (KEYDOWN("DOWN") - KEYDOWN("UP")) * s;
    IF dx != 0 { IF open(x + dx, y) { x += dx; } ELSE { x = ROUND(x); } }
    IF dy != 0 { IF open(x, y + dy) { y += dy; } ELSE { y = ROUND(y); } }
    oil = MAX(18, 100 - DIV(CLOCK() - began, 700));
    FOR i = LEN(jars) - 1 TO 0 STEP -1 { IF ABS(jars[i][0] - x) + ABS(jars[i][1] - y) < 0.8 { REMOVE(jars, i); began = CLOCK(); BEEP(520, 40); BEEP(780, 60); } }
    IF FLOOR(x + 0.5) == W - 2 AND FLOOR(y + 0.5) == H - 2 { level++; TUNE("C5 E5 G5 C6:2", 80); dig(); }
    FLOAT cx = x * Z - 114; FLOAT cy = y * Z - 69; FLOAT r = 22 + oil * 0.45 + SIN(CLOCK() / 90) * 1.5;
    CLS(BLACK);
    FOR v = MAX(0, FLOOR(y - 7)) TO MIN(H - 1, FLOOR(y + 7)) { FOR u = MAX(0, FLOOR(x - 10)) TO MIN(W - 1, FLOOR(x + 11)) {
        FLOAT far = SQRT((u - x) * (u - x) + (v - y) * (v - y)) * Z;
        IF far < r + 8 {
            INT a = u * Z - cx; INT b = v * Z - cy; INT near = far < r * 0.7;
            IF m[v][u] { RECT(a, b, Z, Z, near ? BROWN : DGRAY); LINE(a, b + 5, a + 11, b + 5, BLACK); LINE(a, b + 11, a + 11, b + 11, BLACK); LINE(a + 5, b, a + 5, b + 5, BLACK); LINE(a + 10, b + 6, a + 10, b + 11, BLACK); }
            ELSE { FOR q = 0 TO 5 { PIXEL(a + q * 7 % 12, b + q * 5 % 12, near ? BROWN : DGRAY); } }
            IF u == W - 2 AND v == H - 2 { RECT(a + 1, b, 10, 12, YELLOW); RECT(a + 3, b + 3, 6, 9, WHITE); }
        }
    } }
    FOR j IN jars { FLOAT far = SQRT((j[0] - x) * (j[0] - x) + (j[1] - y) * (j[1] - y)) * Z; IF far < r { INT a = j[0] * Z - cx; INT b = j[1] * Z - cy; DISC(a + 6, b + 7, 3, LRED); RECT(a + 5, b + 2, 3, 3, YELLOW); } }
    DRAW(hero, x * Z - cx + 2, y * Z - cy + 2);
    RECT(0, 140, 240, 10, BLUE); TEXT(3, 141, "Maze " + level, WHITE); TEXT(80, 141, "Oil", LGRAY); RECT(108, 143, oil, 4, oil < 35 ? LRED : YELLOW);
    SHOW();
}
