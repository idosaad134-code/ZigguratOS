// every { } block has its own variables
INT x = 1; { INT x = 2; PRINT x; { STR x = "three"; PRINT x; } PRINT x; } PRINT x;
FOR c = 0 TO 1 { OUT(c, " "); } FOR c IN ["a", "b"] { OUT(c, " "); } { LIST c = [9]; PRINT c; } FOR c = 5 TO 6 { OUT(c, " "); } PRINT;
INT i = 100; FOR i = 1 TO 3 { } PRINT "after the loop:", i;
FUNC loops() { INT n = 0; FOR i = 1 TO 4 { FOR k IN [1, 2] { INT i2 = i * k; n += i2; } } RETURN n; }
FOR i = 1 TO 2 { OUT(loops(), "at", i, " "); } PRINT;
FUNC later() { RETURN total * 2; } INT total = 21; PRINT later();
FUNC shadow(v) { IF v > 0 { INT v = v * 10; PRINT v; } RETURN v; } PRINT shadow(4);
FOR (INT q = 0; q < 2; q++) { INT q2 = q * q; OUT(q2, " "); } TRY { PRINT q; } CATCH e { PRINT "|", e; }
WHILE total > 19 { INT total2 = total; total--; } TRY { FAIL("a"); } CATCH total2 { PRINT total2; }
LIST made = []; FOR n = 1 TO 3 { LIST one = []; PUSH(one, n); PUSH(made, one); } PRINT made;
FUNC tree(d) { IF d == 0 { RETURN "."; } STR left = tree(d - 1); STR right = tree(d - 1); RETURN "(" + left + right + ")"; } PRINT tree(3);
STR word = "text"; FOR word = 1 TO 3 { OUT(word * 2, " "); } PRINT word; FUNC inside() { LIST p = [7]; FOR p = 1 TO 2 { OUT(p, " "); } RETURN p; } PRINT inside();
