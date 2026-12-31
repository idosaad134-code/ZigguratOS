// A small game: keep the ball in the air. Left and Right move the paddle.
WINDOW(200, 140, "Paddle");
FLOAT x = 100; FLOAT y = 120; FLOAT dx = 0.7; FLOAT dy = -1.1;
INT paddle = 80; INT score = 0; INT over = FALSE;
LIST bricks = [];

FUNC build() {
    bricks = [];
    FOR row = 0 TO 3 {
        FOR col = 0 TO 9 { PUSH(bricks, [col * 20, 12 + row * 8, [LRED, YELLOW, LGREEN, LCYAN][row]]); }
    }
}
build();

WHILE (OPENED()) {
    IF KEYDOWN("LEFT") { paddle = MAX(0, paddle - 3); }
    IF KEYDOWN("RIGHT") { paddle = MIN(160, paddle + 3); }
    IF over AND KEYDOWN("SPACE") { over = FALSE; x = paddle + 20; y = 120; dy = -1.1; score = 0; build(); }

    IF NOT over {
        x += dx; y += dy;
        IF x < 2 OR x > 197 { dx = -dx; BEEP(300, 20); }
        IF y < 2 { dy = -dy; }
        IF y > 128 AND y < 133 AND x > paddle AND x < paddle + 40 AND dy > 0 {
            dy = -dy * 1.02;
            dx = (x - paddle - 20) / 12;
            BEEP(440, 30);
        }
        IF y > 145 { over = TRUE; TUNE("E4 D4 C4", 120); }
        FOR i = LEN(bricks) - 1 TO 0 STEP -1 {
            LIST b = bricks[i];
            IF x >= b[0] AND x < b[0] + 20 AND y >= b[1] AND y < b[1] + 8 {
                REMOVE(bricks, i); dy = -dy; score += 10; BEEP(660, 30); BREAK;
            }
        }
        IF LEN(bricks) == 0 { build(); }
    }

    CLS(BLACK);
    FOR b IN bricks { RECT(b[0], b[1], 19, 7, b[2]); }
    RECT(paddle, 131, 40, 4, WHITE);
    DISC(x, y, 2, YELLOW);
    TEXT(2, 2, "Score " + score, LGRAY);
    IF over { TEXT(44, 66, "Space: again", WHITE); }
    SHOW();
}
