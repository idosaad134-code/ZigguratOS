// Conway's Game of Life. Mouse: draw. Right button: erase. Space: run or stop. R: random. C: clear. G: glider gun.
INT W = 80; INT H = 50; LIST g = FILL(W * H, 0); INT run = TRUE; INT age = 0; INT speed = 2;
FUNC scatter() { FOR i = 0 TO W * H - 1 { g[i] = RAND(4) == 0; } age = 0; }
FUNC gun() {
    g = FILL(W * H, 0); age = 0;
    LIST rows = ["........................O", "......................O.O", "............OO......OO............OO", "...........O...O....OO............OO", "OO........O.....O...OO", "OO........O...O.OO....O.O", "..........O.....O.......O", "...........O...O", "............OO"];
    FOR j = 0 TO LEN(rows) - 1 { FOR i = 0 TO LEN(rows[j]) - 1 { IF rows[j][i] == "O" { g[(j + 5) * W + i + 5] = 1; } } }
}
FUNC step() {
    LIST n = FILL(W * H, 0); INT k = 0;
    FOR k = 0 TO W * H - 1 { IF g[k] {                   // every living cell tells its neighbours
        INT x = k % W; INT up = (k - W + W * H) % (W * H) - x; INT here = k - x; INT dn = (k + W) % (W * H) - x; INT l = (x + W - 1) % W; INT r = (x + 1) % W;
        n[up + l] += 1; n[up + x] += 1; n[up + r] += 1; n[here + l] += 1; n[here + r] += 1; n[dn + l] += 1; n[dn + x] += 1; n[dn + r] += 1;
    } }
    FOR k = 0 TO W * H - 1 { INT q = n[k]; IF q == 3 { g[k] = g[k] + 1; } ELSE IF q == 2 AND g[k] { g[k] = g[k] + 1; } ELSE { g[k] = 0; } }
    age++;
}
gun(); WINDOW(W * 3, H * 3 + 12, "Game of Life"); INT t = 0;
WHILE OPENED() {
    STR key = KEY();
    IF key == "SPACE" { run = NOT run; } IF key == "R" { scatter(); } IF key == "C" { g = FILL(W * H, 0); run = FALSE; } IF key == "G" { gun(); }
    INT x = DIV(MOUSEX(), 3); INT y = DIV(MOUSEY(), 3);
    IF x < W AND y < H { IF MOUSEDOWN(1) { g[y * W + x] = 1; } IF MOUSEDOWN(3) { g[y * W + x] = 0; } }
    t++; IF run AND t % speed == 0 { step(); }
    CLS(BLACK);
    FOR k = 0 TO W * H - 1 { INT a = g[k]; IF a { RECT(k % W * 3, DIV(k, W) * 3, 2, 2, a < 2 ? WHITE : a < 6 ? YELLOW : a < 20 ? LGREEN : CYAN); } }
    RECT(0, H * 3, W * 3, 12, BLUE); TEXT(3, H * 3 + 2, (run ? "Year " + age : "Stopped") + "  R random  C clear", WHITE);
    SHOW();
}
