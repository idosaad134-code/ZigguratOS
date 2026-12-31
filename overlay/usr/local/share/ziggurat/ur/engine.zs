// ---------------------------------------------------------------- the game itself
// Everything above comes from Ur Maker. From here on it's a normal program: change what you like!
INT W = 240; INT H = 176; INT level = 0; INT score = 0; INT hearts = lives; STR state = "title"; INT since = 0;
LIST m = []; LIST foes = []; LIST bits = []; FLOAT x = 0; FLOAT y = 0; FLOAT vy = 0; INT face = 0; INT ground = FALSE; INT keys = 0; INT gems = 0; INT safe = 0; INT sx = 0; INT sy = 0; INT frame = 0;

FUNC load_level() {
    m = []; foes = []; bits = []; vy = 0; keys = 0; gems = 0; frame = 0;
    FOR row IN levels[level] { PUSH(m, LIST(row)); }
    FOR j = 0 TO LEN(m) - 1 { FOR i = 0 TO LEN(m[j]) - 1 {
        STR t = m[j][i];
        IF t == "@" { sx = i * 16; sy = j * 16; m[j][i] = "."; }
        IF t == "e" { PUSH(foes, [i * 16, j * 16, 0.6]); m[j][i] = "."; }
        IF t == "o" { gems++; }
    } }
    x = sx; y = sy; safe = 60;
}
FUNC tile(px, py) {
    INT i = FLOOR(px / 16); INT j = FLOOR(py / 16);
    IF i < 0 OR i >= LEN(m[0]) { RETURN "#"; }
    IF j < 0 OR j >= LEN(m) { RETURN "."; }
    RETURN m[j][i];
}
FUNC hard(px, py) { STR t = tile(px, py); RETURN t == "#" OR t == "L"; }
FUNC free(px, py) { RETURN NOT (hard(px + 3, py + 2) OR hard(px + 12, py + 2) OR hard(px + 3, py + 15) OR hard(px + 12, py + 15) OR hard(px + 3, py + 9) OR hard(px + 12, py + 9)); }
FUNC set(px, py, t) { m[FLOOR(py / 16)][FLOOR(px / 16)] = t; }
FUNC sparks(px, py, c) { REPEAT 10 { PUSH(bits, [px, py, RAND() * 4 - 2, RAND() * -3, 20, c]); } }
FUNC hurt() {
    IF safe { RETURN; }
    hearts--; TUNE("E3 C3", 90); sparks(x + 8, y + 8, LRED);
    IF hearts <= 0 { state = "over"; since = 0; } ELSE { x = sx; y = sy; vy = 0; safe = 90; }
}
FUNC touch() {                                        // what the hero stands on or runs into
    FOR p IN [[8, 8], [4, 14], [11, 14], [4, 3], [11, 3]] {
        FLOAT px = x + p[0]; FLOAT py = y + p[1]; STR t = tile(px, py);
        IF t == "o" { set(px, py, "."); gems--; score += 10; BEEP(880, 30); BEEP(1175, 50); sparks(px, py, YELLOW); }
        IF t == "k" { set(px, py, "."); keys++; TUNE("G4 C5", 60); }
        IF t == "h" { set(px, py, "."); hearts = MIN(hearts + 1, 9); TUNE("C5 G5", 60); }
        IF t == "^" { hurt(); RETURN; }
        IF t == "D" AND (gems == 0 OR NOT collect) { score += 50; TUNE("C5 E5 G5 C6:2", 80); level++; IF level >= LEN(levels) { state = "won"; since = 0; level = 0; } ELSE { load_level(); } RETURN; }
    }
}
FUNC open_locks() {
    FOR p IN [[-1, 8], [16, 8], [8, -1], [8, 16]] { IF tile(x + p[0], y + p[1]) == "L" AND keys > 0 { set(x + p[0], y + p[1], "."); keys--; BEEP(300, 40); BEEP(200, 60); } }
}
FUNC walk() {
    FLOAT dx = (KEYDOWN("RIGHT") - KEYDOWN("LEFT")) * speed;
    IF dx != 0 { face = dx < 0; IF free(x + dx, y) { x += dx; } ELSE { x = ROUND(x); } }
    IF side {
        INT jump = KEYDOWN("UP") OR KEYDOWN("SPACE");
        IF jump AND ground { vy = -6; BEEP(330, 40); }
        IF NOT jump AND vy < -2 { vy = -2; }                       // a short press is a small jump
        vy = MIN(vy + 0.32, 5); ground = FALSE;
        FLOAT ny = y + vy;
        IF vy > 0 {
            INT row = FLOOR((ny + 15.9) / 16); INT foot = row * 16 - 16;
            FOR side_x IN [3, 12] {
                STR t = tile(x + side_x, row * 16 + 1);
                IF y <= foot + 0.1 AND ny >= foot AND (t == "#" OR t == "L" OR t == "=" OR t == "s") { ny = foot; vy = 0; ground = TRUE; IF t == "s" { vy = -8.4; ground = FALSE; BEEP(500, 40); BEEP(800, 60); BREAK; } }
            }
        } ELSE IF NOT free(x, ny) { ny = CEIL(ny / 16) * 16 - 2; vy = 0; IF NOT free(x, ny) { ny = y; } }
        y = ny;
        IF y > LEN(m) * 16 { safe = 0; hurt(); }
    } ELSE {
        FLOAT dy = (KEYDOWN("DOWN") - KEYDOWN("UP")) * speed;
        IF dy != 0 { IF free(x, y + dy) { y += dy; } ELSE { y = ROUND(y); } }
    }
    open_locks(); touch();
}
FUNC move_foes() {
    FOR i = LEN(foes) - 1 TO 0 STEP -1 {
        LIST f = foes[i]; FLOAT nx = f[0] + f[2]; FLOAT edge = f[2] > 0 ? nx + 15 : nx; STR below = tile(edge, f[1] + 17);
        IF hard(edge, f[1] + 8) OR (side AND NOT HAS(["#", "=", "L"], below)) { f[2] = -f[2]; } ELSE { f[0] = nx; }
        IF ABS(f[0] - x) < 11 AND ABS(f[1] - y) < 12 {
            IF side AND vy > 0.5 AND y < f[1] - 4 { REMOVE(foes, i); vy = -4; score += 20; BEEP(200, 50); sparks(f[0] + 8, f[1] + 8, LGREEN); } ELSE { hurt(); }
        }
    }
}
FUNC words(y0, t, c, z) { TEXT(W / 2 - LEN(t) * 4 * z + 1, y0 + 1, t, BLACK, z); TEXT(W / 2 - LEN(t) * 4 * z, y0, t, c, z); }

WINDOW(W, H, name); load_level();
WHILE OPENED() {
    frame++; since++;
    IF state == "play" { IF safe { safe--; } walk(); IF state == "play" { move_foes(); } }
    ELSE IF since > 25 AND (KEYDOWN("SPACE") OR KEYDOWN("ENTER")) { IF state != "title" { score = 0; hearts = lives; level = 0; load_level(); } state = "play"; }
    INT cx = CLAMP(x - 112, 0, MAX(0, LEN(m[0]) * 16 - W)); INT cy = CLAMP(y - 80, 0, MAX(0, LEN(m) * 16 - H));
    CLS(back);
    TILES(m, pic, -cx, -cy, 16);
    FOR f IN foes { DRAW(pic["e"], f[0] - cx, f[1] - cy - (DIV(frame, 8) % 2), 1, f[2] < 0); }
    IF safe % 8 < 5 { DRAW(pic["@"], x - cx, y - cy, 1, face); }
    FOR i = LEN(bits) - 1 TO 0 STEP -1 { LIST b = bits[i]; b[0] += b[2]; b[1] += b[3]; b[3] += 0.25; b[4] -= 1; PIXEL(b[0] - cx, b[1] - cy, b[5]); PIXEL(b[0] - cx + 1, b[1] - cy, b[5]); IF b[4] <= 0 { REMOVE(bits, i); } }
    RECT(0, 0, W, 11, BLACK); FOR i = 1 TO hearts { TEXT(i * 9 - 5, 2, "♥", LRED); } TEXT(W / 2 - 24, 2, PAD(score, -5, "0"), WHITE); TEXT(W - 76, 2, "Level " + (level + 1), YELLOW); FOR i = 1 TO keys { DRAW(pic["k"], W / 2 + 16 + i * 10, -3); }
    IF state == "title" { words(50, name, YELLOW, LEN(name) < 14 ? 2 : 1); words(80, side ? "Arrows run and jump" : "Arrows walk", WHITE, 1); IF DIV(since, 20) % 2 { words(100, "Space: start", LCYAN, 1); } }
    IF state == "over" { words(60, "Game over", LRED, 2); words(90, "Space: try again", WHITE, 1); }
    IF state == "won" { words(50, "You did it!", YELLOW, 2); words(80, "Score " + score, WHITE, 1); words(100, "Space: once more", LCYAN, 1); IF since % 6 == 0 { sparks(cx + RAND(W), cy + 30, PICK([YELLOW, LRED, LCYAN, LGREEN])); } }
    SHOW();
}
