#!/bin/bash
# Checks the Ziggurat Script language: programs with known output, mistakes with known messages, and speed.
zs=${1:-/work/zigui}; run() { "$zs" zs "$@"; }
cd "$(dirname "$0")/zs" || exit 1
fail=0; bad() { echo "WRONG $*"; fail=1; }
export HOME=$(mktemp -d)
for t in *.zs; do
    [ -e "${t%.zs}.out" ] || continue
    if run "$t" one two > /tmp/zs.out 2>&1 && diff "${t%.zs}.out" /tmp/zs.out > /tmp/zs.diff; then echo "ok    $t"; else bad "$t"; head -20 /tmp/zs.diff; fi
done
err() { got=$(run -e "$1" 2>&1 >/dev/null | head -1); if [[ $got == *"$2"* ]]; then echo "ok    mistake: $2"; else bad "$1 -> $got (expected: $2)"; fi; }
err 'PRINT 1 + ;' 'expected a value here, but found ;'
err 'PRINT 1' 'expected ; at the end of this line, but found the end of the program'
err 'print "x";' 'print has to be written in capitals: PRINT'
err 'x = 5;' 'there is no variable called x yet'
err 'PRINT x;' 'there is no variable called x'
err 'PRNT(5);' 'there is no function called PRNT'
err 'PRINT LENN("a");' 'Did you mean LEN?'
err 'PRINT SQRT();' 'SQRT is used like this: SQRT(number)'
err 'IF 1 { PRINT 2;' 'this { is never closed'
err 'PRINT 2; }' 'there is a } too many'
err 'BREAK;' 'BREAK only works inside a loop'
err 'PRINT "abc;' 'missing its closing "'
err 'FUNC f(a) { } f();' 'f needs 1 value, but got 0'
err 'FUNC f() { RETURN f(); } f();' 'calls itself too many times'
err 'PRINT [1] - 2;' "can't do LIST - INT"
err 'INT 3x = 1;' "a name can't start with a number"
err $'PRINT 1;\nPRINT 2;\nPRINT 1/0;' 'line:3:'
err 'FOR i = 1 { }' 'FOR looks like'
err 'IMPORT "nope.zs";' "can't find the file nope.zs"
err 'READ("/nope");' "can't read the file /nope"
[ "$(printf 'INT a = 4\na * 2\nIF a > 1 {\nPRINT "big"\n}\nFUNC sq(n) { RETURN n * n; }\nsq(9)\n1/0\nEXIT()\n' | run 2>/dev/null)" = $'8\nbig\n81' ] && echo "ok    typing line by line" || bad "typing line by line"
s=$(date +%s%N); run -e 'INT n = 0; FOR i = 1 TO 5000000 { IF i % 3 == 0 { n += i; } } PRINT n;'; F2='FUNC fib(n) { IF n < 2 { RETURN n; } RETURN fib(n - 1) + fib(n - 2); } PRINT fib(27);'; m=$(date +%s%N); run -e "$F2"; e=$(date +%s%N)
echo "speed: 5 million loop steps $(( (m - s) / 1000000 )) ms, fib(27) $(( (e - m) / 1000000 )) ms"
exit $fail
