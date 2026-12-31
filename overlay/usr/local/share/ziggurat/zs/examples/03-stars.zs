// Stars drift over the temple.
WINDOW(160, 100, "Stars");
LIST stars = [];
REPEAT 60 {
    PUSH(stars, [RAND(160), RAND(100), RAND(1, 3)]);
}
LIST shine = [DGRAY, LGRAY, WHITE];

WHILE (OPENED()) {
    CLS(BLACK);
    FOR s IN stars {
        s[0] = (s[0] + s[2]) % 160;
        PIXEL(s[0], s[1], shine[s[2] - 1]);
    }
    FOR i = 0 TO 5 {
        RECT(72 - i * 9, 46 + i * 8, 16 + i * 18, 8, BROWN);
        RECT(72 - i * 9, 46 + i * 8, 16 + i * 18, 1, YELLOW);
    }
    RECT(77, 46, 6, 48, LGRAY);
    SHOW();
}
