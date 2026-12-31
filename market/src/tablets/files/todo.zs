// To-do Tablets. One line for every thing. Click ticks it off, right-click removes it.
STR file = "~/Documents/To-do.txt"; LIST list = []; INT off = 0;
IF EXISTS(file) { FOR l IN LINES(file) { IF LEN(TRIM(l)) { PUSH(list, [STARTS(l, "[x]"), TRIM(REPLACE(REPLACE(l, "[x]", ""), "[ ]", ""))]); } } }
FUNC save() { STR t = ""; FOR i IN list { t += (i[0] ? "[x] " : "[ ] ") + i[1] + "\n"; } WRITE(file, t); }
WINDOW(260, 190, "To-do Tablets", 1);
WHILE OPENED() {
    INT left = CLICKED(1); INT right = CLICKED(3); INT mx = MOUSEX(); INT my = MOUSEY(); off = CLAMP(off - WHEEL(), 0, MAX(0, LEN(list) - 10));
    CLS(BROWN); FOR y = 0 TO 189 STEP 3 { FOR x = y % 2 TO 259 STEP 5 { PIXEL(x, y, YELLOW); } }
    RECT(6, 6, 94, 14, BLUE); TEXT(12, 9, "+ New thing", WHITE); INT done = 0; FOR i IN list { done += i[0]; } TEXT(160, 9, done + " of " + LEN(list), WHITE);
    IF left AND mx > 6 AND mx < 96 AND my > 6 AND my < 20 { VAR s = ASKTEXT("What do you have to do?"); IF s != NIL AND s != "" { PUSH(list, [0, s]); save(); } }
    FOR n = off TO MIN(LEN(list), off + 10) - 1 {
        INT y = 26 + (n - off) * 16; LIST i = list[n]; INT hot = my >= y AND my < y + 15 AND mx > 6 AND mx < 254;
        RECT(6, y, 248, 14, hot ? YELLOW : WHITE); FRAME(10, y + 3, 9, 9, BLUE);
        IF i[0] { LINE(12, y + 7, 14, y + 9, RED); LINE(14, y + 9, 17, y + 4, RED); }
        TEXT(24, y + 3, SLICE(i[1], 0, 28), i[0] ? LGRAY : BLUE); IF i[0] { LINE(24, y + 7, 24 + MIN(28, LEN(i[1])) * 8, y + 7, LGRAY); }
        IF hot AND left { i[0] = NOT i[0]; save(); BEEP(i[0] ? 700 : 400, 30); }
        IF hot AND right { IF ASK("Remove \"" + i[1] + "\"?") { REMOVE(list, n); save(); } BREAK; }
    }
    IF LEN(list) == 0 { TEXT(20, 60, "Nothing to do. Lucky you!", WHITE); }
    FPS(30); SHOW();
}
