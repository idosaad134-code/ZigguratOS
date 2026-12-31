# Ziggurat Script

A small language that comes with ZigguratOS. It's made for first programs, for games in 16 colours, and for making the desktop do things by itself.

```
PRINT "Welcome to ZigguratOS!";
INT x = 10;
INT y = 20;
PRINT x + y;
IF (x < y) {
    PRINT "Ziggurat is running!";
}
```

Save it as `hello.zs` and run it:

```
zs hello.zs
```

Or open **Ziggurat Studio** and press F5. Typing just `zs` lets you try things line by line.

## The rules

- Words of the language are written in CAPITALS. Your own names can be anything: `score`, `playerName`, `höhe`.
- Every line ends with `;` and blocks go between `{ }`.
- `// this is a comment` and `/* this too */`

## Variables

| Kind | Holds | Example |
|---|---|---|
| `INT` | whole numbers | `INT lives = 3;` |
| `FLOAT` | numbers with a point | `FLOAT speed = 1.5;` |
| `STR` | text | `STR name = "Ur";` |
| `LIST` | many things in a row | `LIST rows = [1, 2, "three"];` |
| `MAP` | things with a name | `MAP city = {name: "Uruk", people: 40000};` |
| `VAR` | anything | `VAR x = NIL;` |

A variable lives in the `{ }` block where it was made. `NIL` means "nothing". `TRUE` is 1 and `FALSE` is 0.

```
x += 5;   x -= 1;   x *= 2;   x++;   x--;
rows[0] = 99;   rows[-1];          // -1 is the last one
city.people += 1;   city["name"];
```

## Sums and comparing

`+ - * / %` and `^` for powers. `7 / 2` is 3.5; use `DIV(7, 2)` for 3. `+` also joins texts and lists: `"a" + 5` is `"a5"`. `"ab" * 3` is `"ababab"`.

`== != < > <= >=`, and `AND OR NOT`. In between: `score > 10 ? "good" : "try again"`.

## Decisions and loops

```
IF lives == 0 { PRINT "Game over"; }
ELSE IF lives == 1 { PRINT "Careful!"; }
ELSE { PRINT "Go on"; }

FOR i = 1 TO 10 { PRINT i; }
FOR i = 10 TO 0 STEP -2 { PRINT i; }
FOR (INT i = 0; i < 3; i++) { PRINT i; }
FOR name IN ["Ur", "Uruk", "Eridu"] { PRINT name; }
WHILE x < 100 { x *= 2; }
REPEAT 3 { PRINT "Hey!"; }
```

`BREAK;` leaves a loop, `CONTINUE;` goes to the next round.

The counter belongs to the loop and is gone afterwards. Only if there is a number variable with that name already, the loop uses that one.

## Functions

```
FUNC area(w, h = 1) {
    RETURN w * h;
}
PRINT area(3, 4), area(5);
```

Functions can be kept in variables and handed to others: `SORT(names, shorter);`

## When something goes wrong

```
TRY { STR t = READ("diary.txt"); PRINT t; }
CATCH problem { PRINT "Hm:", problem; }
```

`FAIL("message")` makes a problem yourself.

## More than one file

`IMPORT "tools.zs";` reads another program first.

---

# All functions

`zs --list` prints this list too, and Studio has a button for it.

**Numbers:** `ABS` `MIN` `MAX` `ROUND(n, digits)` `FLOOR` `CEIL` `SQRT` `SIN` `COS` `TAN` `ATAN(y, x)` `LOG` `LOG10` `EXP` `DIV(a, b)` `XOR` `SIGN` `CLAMP(value, lowest, highest)` `RAND(6)` (0 to 5) `RAND(1, 6)` `RAND()` (0 to 1) `SEED` and `PI`. Angles are in radians.

**Text:** `LEN` `UPPER` `LOWER` `TRIM` `SPLIT(text, ",")` `JOIN(list, ",")` `FIND(text, what)` (-1 if it isn't there) `HAS(text, what)` `REPLACE(text, old, new)` `SLICE(text, start, count)` `STARTS` `ENDS` `CHR` `ORD` `FORMAT(3.14159, 2)` `PAD(text, width)` (a negative width pads on the left). `INT("42")`, `FLOAT("1.5")` and `STR(7)` turn one kind into another.

**Lists and maps:** `PUSH(list, x)` `POP(list)` `INSERT(list, index, x)` `REMOVE(list, index)` `SORT(list)` `SORT(list, function)` `REVERSE` `SHUFFLE` `PICK(list)` (one by chance) `RANGE(from, to)` `SUM` `FILL(count, value)` `COPY` `KEYS(map)` `HAS(map, name)` `REMOVE(map, name)` `TYPEOF(x)`

**Files:** `READ(file)` `LINES(file)` `WRITE(file, text)` `APPEND(file, text)` `EXISTS` `FILES(folder)` `ISFOLDER` `SIZE` `MAKEFOLDER` `COPYFILE` `MOVEFILE` `TRASH(file)`. `~` is your Home folder.

**In the Shell:** `PRINT a, b;` `OUT(a, b)` (no new line) `INPUT("Your name? ")` `KEY()` `CLEAR()` `COLOR(text, background)` `AT(x, y)`

**Time and system:** `TIME()` `CLOCK()` (milliseconds since the start) `DATE("%H:%M")` `SLEEP(ms)` `RUN("ls")` `ENV` `ARGS` `EXIT()`

## Pictures and games

```
WINDOW(160, 100, "My game");
INT x = 80;
WHILE OPENED() {
    IF KEYDOWN("LEFT")  { x--; }
    IF KEYDOWN("RIGHT") { x++; }
    CLS(BLUE);
    DISC(x, 80, 5, YELLOW);
    TEXT(4, 4, "x = " + x, WHITE);
    SHOW();
}
```

`WINDOW` makes small windows bigger by itself, so that you see the pixels. Nothing appears before `SHOW()`, which also keeps the speed at 60 pictures per second (`FPS(30)` changes that). Esc closes the window.

- **Drawing:** `CLS(colour)` `PIXEL(x, y, c)` `LINE(x1, y1, x2, y2, c)` `RECT(x, y, w, h, c)` `FRAME(x, y, w, h, c)` `CIRCLE(x, y, size, c)` `DISC(x, y, size, c)` `TEXT(x, y, text, c, size)` `GET(x, y)` `PICTURE(file, x, y, w, h)` `ICON("home", x, y)` `WIDTH()` `HEIGHT()`
- **Colours:** `BLACK BLUE GREEN CYAN RED PURPLE BROWN LGRAY DGRAY LBLUE LGREEN LCYAN LRED LPURPLE YELLOW WHITE`, or 0 to 15
- **Sprites:** one letter for each pixel, `0`-`9` and `A`-`F` are colours, `.` is see-through

  ```
  INT gem = SPRITE(["..B..", ".BFB.", "BFB3B", ".B3B.", "..B.."]);
  DRAW(gem, 50, 30);            // DRAW(sprite, x, y, zoom, flip)
  ```
- **Levels:** `TILES(["####", "#..#"], {"#": wall}, x, y, 16)` draws a whole map
- **Keys and mouse:** `KEYDOWN("SPACE")` `KEY()` (the next key, or `""`) `TYPED()` `MOUSEX()` `MOUSEY()` `MOUSEDOWN()` `CLICKED()` `WHEEL()`. Key names: `LEFT RIGHT UP DOWN SPACE ENTER ESC TAB SHIFT CTRL A B C 1 2 3 F1 ...`
- **Sound:** `BEEP(440, 200)` or `BEEP("A4", 200)`, `TUNE("C4 E4 G4 C5:2", 150)`, `PLAY("song.ogg")`

## The desktop

| | |
|---|---|
| `NOTIFY("Title", "text")` | a message in the corner |
| `ASK("Save it?")` `ASKTEXT("Name?")` `ASKFILE()` | questions in a window |
| `OPEN("pigment")` `OPEN("~/Notes.txt")` `OPEN("https://...")` | apps, files, websites |
| `WINDOWS()` `FOCUS(title)` `CLOSE(title)` `PLACE(title, x, y, w, h)` `DESKTOP(2)` | windows |
| `TYPE("hello")` `PRESS("ctrl+s")` `MOUSE(x, y)` `CLICK()` | types and clicks like you |
| `SCREENSHOT(file)` `CLIPBOARD()` `CLIPBOARD("text")` | |
| `SETTING("theme", "night")` `SETTING("wallpaper", "gate")` | settings |

```
// Tidy up every evening
IF HAS(WINDOWS(), "Snake") { CLOSE("Snake"); }
SETTING("theme", "night");
NOTIFY("Good evening", "It's " + DATE("%H:%M") + ".");
```

---

More examples are in Studio under **Examples**, and the games in the Tablet Market are all written in Ziggurat Script: their source is in [`market/src`](../market/src).
