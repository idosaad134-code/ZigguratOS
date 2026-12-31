#!/bin/bash
# Checks the calculator against known answers.
fail=0
check() { got=$(${ZIGUI:-/work/zigui} calc "$1"); if [ "$got" = "$2" ]; then echo "ok    $1 = $got"; else echo "WRONG $1 = $got (expected $2)"; fail=1; fi; }
check "1920*1080" 2073600
check "200+10%" 220
check "200-25%" 150
check "50%*8" 4
check "2*(3+4)^2" 98
check "-2^2" -4
check "2^-1" 0.5
check "2^3^2" 512
check "10/4*2" 5
check "8-3-2" 3
check "0.1+0.2" 0.3
check "√16+1" 5
check "3(2+1)" 9
check "2π" 6.28318530718
check "1/0" "Can't divide by 0"
check "5 5" "Check the sum"
check "(2+3" 5
check "2+" "Check the sum"
check "sqrt(2)^2" 2
check "√(-1)" "No answer"
check "sin(30)" 0.5
check "asin(1)" 90
check "5!" 120
check "3²+4²" 25
check "17 mod 5" 2
check "-7 mod 3" 2
check "0xFF+0b101" 260
check "e^0" 1
check "2e" 5.43656365692
check "log(1000)+ln(e)" 4
check "tan(90)" "No answer"
check "171!" "No answer"
exit $fail
