// The Royal Game of Ur, played in Mesopotamia 4500 years ago.
// Bring your 7 stones home. Rosettes give another turn. A stone on the middle rosette is safe.
INT S = 26; INT OX = 16; INT OY = 40;
LIST mine = FILL(7, 0); LIST theirs = FILL(7, 0);     // 0 waiting, 1-14 on the board, 15 home
INT turn = 0; INT roll = -1; INT wait_until = 0; LIST dice = [0, 0, 0, 0];
STR say = "Click the dice to throw them.";

FUNC cell(who, p) {                                   // where step p of a player's path is
    INT row = who == 0 ? 2 : 0;
    IF p <= 4 { RETURN [4 - p, row]; }
    IF p <= 12 { RETURN [p - 5, 1]; }
    RETURN [20 - p, row];
}
FUNC rosette(p) { RETURN p == 4 OR p == 8 OR p == 14; }
FUNC at(side, p) { RETURN FIND(side, p); }
FUNC can(me, you, k) {
    IF me[k] == 15 OR roll < 1 { RETURN FALSE; }
    INT to = me[k] + roll;
    IF to > 15 { RETURN FALSE; }
    IF to == 15 { RETURN TRUE; }
    IF at(me, to) >= 0 { RETURN FALSE; }
    IF to == 8 AND at(you, 8) >= 0 { RETURN FALSE; }
    RETURN TRUE;
}
FUNC any(me, you) { FOR k = 0 TO 6 { IF can(me, you, k) { RETURN TRUE; } } RETURN FALSE; }
FUNC move(me, you, k) {
    INT to = me[k] + roll; me[k] = to;
    IF to >= 5 AND to <= 12 {
        INT hit = at(you, to);
        IF hit >= 0 { you[hit] = 0; BEEP(180, 90); BEEP(130, 120); RETURN; }
    }
    BEEP(to == 15 ? 880 : rosette(to) ? 660 : 440, 60);
}
FUNC throw() { roll = 0; FOR i = 0 TO 3 { dice[i] = RAND(2); roll += dice[i]; } BEEP(250, 25); BEEP(350, 25); }
FUNC finish(to) {                                     // whose turn is it now?
    IF MIN(mine) == 15 { say = "You won! Click to play again."; turn = 2; TUNE("C4 E4 G4 C5:3", 120); RETURN; }
    IF MIN(theirs) == 15 { say = "The PC won. Click to play again."; turn = 2; TUNE("G4 E4 C4:3", 150); RETURN; }
    IF rosette(to) { say = turn == 0 ? "A rosette: throw again!" : "The PC found a rosette."; } ELSE { turn = 1 - turn; say = turn == 0 ? "Your turn. Click the dice." : "The PC is thinking ..."; }
    roll = -1; wait_until = CLOCK() + 700;
}
FUNC value(k) {                                       // how good a move is for the PC
    INT from = theirs[k]; INT to = from + roll; FLOAT v = to * 0.3 + RAND() * 2;
    IF to == 15 { v += 8; } IF rosette(to) { v += 9; } IF from == 8 { v -= 5; }
    IF to >= 5 AND to <= 12 {
        IF at(mine, to) >= 0 { v += 10 + to * 0.6; }
        IF NOT rosette(to) { FOR d = 1 TO 4 { IF at(mine, to - d) >= 0 { v -= 2; } } }
    }
    IF from >= 5 AND from <= 12 AND from != 8 { FOR d = 1 TO 4 { IF at(mine, from - d) >= 0 { v += 2; } } }
    RETURN v;
}
FUNC stone(x, y, who, glow) {
    DISC(x, y, 9, BLACK); DISC(x, y, 8, who == 0 ? WHITE : BLUE); FOR a = 0 TO 4 { DISC(x + COS(a * 1.2566) * 4, y + SIN(a * 1.2566) * 4, 1, who == 0 ? BLUE : WHITE); }
    IF glow { CIRCLE(x, y, 10, YELLOW); CIRCLE(x, y, 11, YELLOW); }
}
FUNC square(c, r) {
    INT x = OX + c * S; INT y = OY + r * S;
    RECT(x, y, S - 1, S - 1, BROWN); RECT(x + 2, y + 2, S - 5, S - 5, YELLOW);
    IF (c == 0 AND r != 1) OR (c == 6 AND r != 1) OR (c == 3 AND r == 1) {
        FOR a = 0 TO 7 { DISC(x + 12 + COS(a * PI / 4) * 7, y + 12 + SIN(a * PI / 4) * 7, 2, a % 2 ? LRED : BLUE); }
        DISC(x + 12, y + 12, 2, WHITE);
    } ELSE IF (c + r) % 2 { FOR i = 0 TO 4 { DISC(x + 12 + [0, -6, 6, -6, 6][i], y + 12 + [0, -6, -6, 6, 6][i], 1, RED); } }
    ELSE { FRAME(x + 5, y + 5, S - 11, S - 11, LBLUE); FRAME(x + 8, y + 8, S - 17, S - 17, RED); }
}
FUNC click(x, y, w, h) { RETURN MOUSEX() >= x AND MOUSEX() < x + w AND MOUSEY() >= y AND MOUSEY() < y + h; }

WINDOW(296, 180, "Royal Game of Ur");
WHILE OPENED() {
    INT pressed = CLICKED();
    CLS(BLUE);
    FOR y = 0 TO 17 { FOR x = y % 2 TO 29 STEP 2 { PIXEL(x * 10 + 5, y * 10 + 5, LBLUE); } }
    RECT(OX - 5, OY - 5, 8 * S + 9, 3 * S + 9, BLACK);
    FOR r = 0 TO 2 { FOR c = 0 TO 7 { IF r == 1 OR (c != 4 AND c != 5) { square(c, r); } } }
    IF turn == 0 AND roll == 0 AND CLOCK() > wait_until { say = "Nothing thrown."; finish(0); }
    IF turn == 0 AND roll > 0 AND NOT any(mine, theirs) AND CLOCK() > wait_until { say = "You can't move."; finish(0); }
    INT home0 = 0; INT home1 = 0; INT wait0 = 0; INT wait1 = 0; INT chosen = -1;
    FOR k = 0 TO 6 {
        IF theirs[k] == 0 { stone(24 + wait1 * 12, 24, 1, FALSE); wait1++; } ELSE IF theirs[k] == 15 { home1++; } ELSE { LIST c = cell(1, theirs[k]); stone(OX + c[0] * S + 12, OY + c[1] * S + 12, 1, FALSE); }
    }
    FOR k = 0 TO 6 {
        INT glow = turn == 0 AND can(mine, theirs, k); INT x = 24 + wait0 * 12; INT y = 134;
        IF mine[k] == 15 { home0++; CONTINUE; }
        IF mine[k] == 0 { wait0++; } ELSE { LIST c = cell(0, mine[k]); x = OX + c[0] * S + 12; y = OY + c[1] * S + 12; }
        stone(x, y, 0, glow);
        IF glow AND pressed AND click(x - 10, y - 10, 20, 20) { chosen = k; }
    }
    TEXT(150, 20, "Home " + home1, WHITE); TEXT(150, 130, "Home " + home0, WHITE);
    RECT(235, 45, 52, 60, BLACK); FRAME(235, 45, 52, 60, roll < 0 AND turn == 0 ? YELLOW : LBLUE);
    FOR i = 0 TO 3 {
        INT x = 242 + i % 2 * 22; INT y = 55 + INT(i / 2) * 26;
        IF roll < 0 AND turn == 0 { y += SIN(CLOCK() / 150 + i) * 2; }
        FOR j = 0 TO 11 { LINE(x + 8 - j * 0.7, y + j, x + 8 + j * 0.7, y + j, roll >= 0 AND dice[i] ? WHITE : LGRAY); }
        IF roll >= 0 AND dice[i] { DISC(x + 8, y + 3, 1, RED); }
    }
    RECT(0, 158, 296, 22, BLACK); TEXT(6, 165, say, YELLOW);
    IF turn == 2 { IF pressed { mine = FILL(7, 0); theirs = FILL(7, 0); turn = 0; roll = -1; say = "Click the dice to throw them."; } }
    ELSE IF turn == 0 {
        IF chosen >= 0 { INT to = mine[chosen] + roll; move(mine, theirs, chosen); finish(to); }
        ELSE IF roll < 0 AND (KEYDOWN("SPACE") OR (pressed AND click(235, 45, 52, 60))) { throw(); say = roll ? "You threw " + roll + ". Click a glowing stone." : "You threw 0."; wait_until = CLOCK() + 900; }
    } ELSE IF CLOCK() > wait_until {
        IF roll < 0 { throw(); say = "The PC threw " + roll + "."; wait_until = CLOCK() + 800; }
        ELSE {
            INT best = -1; FLOAT top = -99;
            FOR k = 0 TO 6 { IF can(theirs, mine, k) { FLOAT v = value(k); IF v > top { top = v; best = k; } } }
            IF best >= 0 { INT to = theirs[best] + roll; move(theirs, mine, best); finish(to); } ELSE { finish(0); }
        }
    }
    SHOW();
}
