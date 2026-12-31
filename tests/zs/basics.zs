// numbers
PRINT 7 / 2, 8 / 2, DIV(7, 2), 7 % 3, -7 % 3, 2 ^ 10, -2 ^ 2, 2 ^ -1, 0xFF, 1e3, 1.50;
PRINT 1 + 2 * 3, (1 + 2) * 3, 10 - 3 - 2, 5 > 3, 5 == 5.0, "5" == 5, 1 < 2 AND 2 < 3, NOT 1 == 2, !0;
PRINT 6 & 3, 6 | 3, 1 << 4, 256 >> 2, ~0, XOR(6, 3), 5 > 3 ? "yes" : "no";
INT i = 7 / 2; FLOAT f = 3; STR s = 12; PRINT i, f, s + 1;
i += 2; i *= 3; i--; PRINT i; f /= 2; PRINT f;
PRINT ROUND(2.567, 2), ROUND(2.5), FLOOR(-1.5), CEIL(1.2), ABS(-4), MIN(3, 1, 2), MAX([4, 9, 2]), SIGN(-3), CLAMP(15, 0, 10);
PRINT FORMAT(3.14159, 2), PAD("ab", 5) + "|", PAD(7, -3, "0"), FORMAT(SIN(PI / 2), 1);
// text
STR t = "Ziggurat";
PRINT LEN(t), t[0], t[-1], UPPER(t), LOWER(t), FIND(t, "gur"), SLICE(t, 2, 3), REPLACE(t, "g", "G"), HAS(t, "rat"), t * 2;
PRINT SPLIT("a,b,,c", ","), SPLIT("  two   words "), JOIN([1, "x", 2.5], "-"), TRIM("  hi  ") + "!", STARTS(t, "Zig"), ENDS(t, "rat");
PRINT "שלום"[0], LEN("שלום"), SLICE("שלום", 1, 2), CHR(9608), ORD("A"), "tab\tq\"uote\\";
// lists and maps
LIST l = [3, 1, 2]; PUSH(l, 5, 4); PRINT l, LEN(l), POP(l), SORT(l), REVERSE(l), SUM(l); l[0] = 99; l[LEN(l)] = 7; PRINT l; INSERT(l, 1, "in"); PRINT REMOVE(l, 0), l, FIND(l, 7);
MAP m = { name: "Ur", "age": 5000, list: [1, 2] }; m.king = "Shulgi"; m["age"] += 26; PRINT m, m.name, m["age"], m.list[1], KEYS(m), HAS(m, "king"), HAS(m, "queen"); REMOVE(m, "king"); PRINT LEN(m);
VAR c = COPY(m); c.name = "Uruk"; PRINT m.name, c.name, RANGE(5), RANGE(2, 8, 3), RANGE(3, 0, -1), FILL(3, 0), [1, 2] + [3], [1, [2]] == [1, [2]];
// loops
FOR k = 1 TO 5 { IF k == 3 CONTINUE; IF k == 5 BREAK; OUT(k, " "); } PRINT "";
FOR k = 10 TO 0 STEP -5 { OUT(k, " "); } FOR (INT j = 0; j < 3; j++) { OUT(j, " "); } FOR ch IN "ab" { OUT(ch, " "); } FOR key IN m { OUT(key, " "); } PRINT;
INT w = 0; WHILE w < 3 { w++; } REPEAT 4 { w += 10; } PRINT w;
// functions
FUNC add(a, b = 10) { RETURN a + b; }
FUNC fact(INT n) { IF n < 2 { RETURN 1; } RETURN n * fact(n - 1); }
FUNC fib(n) { RETURN n < 2 ? n : fib(n - 1) + fib(n - 2); }
FUNC nothing() { }
FUNC byLength(a, b) { RETURN LEN(a) - LEN(b); }
PRINT add(1), add(1, 2), fact(10), fib(15), nothing(), SORT(["ccc", "a", "bb"], byLength), TYPEOF(add), TYPEOF(1.5), TYPEOF([]), TYPEOF(NIL);
INT total = 0; FUNC count() { total += 1; LIST q = []; PUSH(q, total); RETURN q; } count(); PRINT count(), total;
VAR op = add; PRINT op(5, 6);
FUNC deep(n) { IF n == 0 { RETURN 0; } RETURN 1 + deep(n - 1); } PRINT deep(15000);
// errors that are caught
TRY { PRINT 1 / 0; } CATCH e { PRINT "caught:", e; }
TRY { LIST z = [1]; PRINT z[5]; } CATCH e { PRINT "caught:", e; }
TRY { INT bad = "x"; } CATCH e { PRINT "caught:", e; }
TRY { FAIL("my own"); } CATCH e { PRINT "caught:", e; }
PRINT INT("42") + 1, FLOAT("2.5"), STR(5) + "5", INT(3.9), LIST("abc"), INT("-7");
/* a comment
   over lines */ PRINT "end";
