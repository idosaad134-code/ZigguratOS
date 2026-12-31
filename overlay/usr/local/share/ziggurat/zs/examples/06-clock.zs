// A clock with hands, drawn with a little trigonometry.
WINDOW(120, 120, "Clock");
FUNC hand(turn, length, colour) {
    LINE(60, 60, 60 + SIN(turn * 2 * PI) * length, 60 - COS(turn * 2 * PI) * length, colour);
}
WHILE (OPENED()) {
    LIST t = SPLIT(DATE("%H:%M:%S"), ":");
    FLOAT s = INT(t[2]); FLOAT m = INT(t[1]) + s / 60; FLOAT h = INT(t[0]) + m / 60;
    CLS(BLUE);
    DISC(60, 60, 54, WHITE);
    CIRCLE(60, 60, 54, YELLOW);
    FOR i = 1 TO 12 {
        FLOAT a = i / 12 * 2 * PI;
        TEXT(60 + SIN(a) * 45 - LEN(STR(i)) * 4, 57 - COS(a) * 45, i, BLUE);
    }
    hand(h / 12, 26, BLACK); hand(m / 60, 40, BLACK); hand(s / 60, 42, RED);
    DISC(60, 60, 2, RED);
    FPS(10);
    SHOW();
}
