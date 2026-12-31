// The Mandelbrot set. Click: closer. Right-click: back. S: save as a picture.
INT W = 200; INT H = 130; FLOAT cx = -0.6; FLOAT cy = 0; FLOAT z = 0.016; INT row = 0; LIST c = [BLACK, BLUE, LBLUE, LCYAN, WHITE, YELLOW, LRED, RED, PURPLE, LPURPLE];
FUNC colour(px, py) {
    FLOAT a = cx + (px - 100) * z; FLOAT b = cy + (py - 65) * z; FLOAT x = 0; FLOAT y = 0; FLOAT u = 0; FLOAT v = 0; INT n = 0;
    WHILE u + v < 4 AND n < 90 { y = 2 * x * y + b; x = u - v + a; u = x * x; v = y * y; n++; }
    IF n == 90 { RETURN BLACK; }
    RETURN c[1 + DIV(n + ((px + py) % 2), 2) % 9];
}
WINDOW(W, H, "Mandelbrot");
WHILE OPENED() {
    IF CLICKED(1) { cx += (MOUSEX() - 100) * z; cy += (MOUSEY() - 65) * z; z /= 2.5; row = 0; }
    IF CLICKED(3) { z *= 2.5; row = 0; }
    IF KEY() == "S" { SCREENSHOT("~/Pictures/mandelbrot.png"); NOTIFY("Mandelbrot", "Saved in Pictures."); }
    INT until = CLOCK() + 14;
    WHILE row < H AND CLOCK() < until { FOR x = 0 TO W - 1 { PIXEL(x, row, colour(x, row)); } row++; }
    SHOW();
}
