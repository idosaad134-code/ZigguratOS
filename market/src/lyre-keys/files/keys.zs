// Lyre Keys. The letter keys are the strings. Enter: record. Space: play it back.
LIST names = ["A", "W", "S", "E", "D", "F", "T", "G", "Y", "H", "U", "J", "K", "O", "L", "P", ";"];
LIST notes = ["C4", "C#4", "D4", "D#4", "E4", "F4", "F#4", "G4", "G#4", "A4", "A#4", "B4", "C5", "C#5", "D5", "D#5", "E5"];
LIST glow = FILL(17, 0); LIST song = []; INT rec = FALSE; INT began = 0; INT play = -1; INT at = 0;
FUNC sound(i) { BEEP(notes[i], 180); glow[i] = 14; IF rec { PUSH(song, [CLOCK() - began, i]); } }
WINDOW(228, 120, "Lyre Keys");
WHILE OPENED() {
    STR k = KEY(); IF k == "semicolon" { k = ";"; }
    IF k == "ENTER" { rec = NOT rec; play = -1; IF rec { song = []; began = CLOCK(); } }
    ELSE IF k == "SPACE" AND LEN(song) { rec = FALSE; play = CLOCK(); at = 0; }
    ELSE IF k != "" { INT i = FIND(names, k); IF i >= 0 { sound(i); } }
    IF CLICKED() { INT i = DIV(MOUSEX() - 12, 12); IF i >= 0 AND i < 17 { sound(i); } }
    IF play >= 0 { WHILE at < LEN(song) { IF CLOCK() - play < song[at][0] { BREAK; } sound(song[at][1]); at++; } IF at >= LEN(song) { play = -1; } }
    CLS(BLACK); RECT(4, 8, 220, 5, YELLOW); RECT(4, 92, 220, 8, BROWN); RECT(4, 92, 220, 1, YELLOW); RECT(4, 8, 4, 90, BROWN); RECT(220, 8, 4, 90, BROWN);
    FOR i = 0 TO 16 {
        INT x = 18 + i * 12; INT sharp = LEN(notes[i]) == 3; FLOAT a = glow[i] / 4;
        FOR y = 13 TO 91 { PIXEL(x + SIN(y * PI / 39) * a * SIN(CLOCK() / 9), y, glow[i] ? [LRED, YELLOW, LGREEN, LCYAN, LPURPLE][i % 5] : sharp ? DGRAY : LGRAY); }
        IF glow[i] { glow[i] = glow[i] - 1; }
        TEXT(x - 4, 94, names[i], sharp ? BLACK : WHITE);
    }
    TEXT(6, 107, rec ? "Recording ... Enter: stop" : play >= 0 ? "Playing" : LEN(song) ? "Space: play  Enter: new" : "Enter: record a song", rec ? LRED : LGRAY);
    SHOW();
}
