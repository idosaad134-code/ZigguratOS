#!/bin/bash
# Compiles the desktop with the compiler's memory checker and lets the step files use it on invisible screens, side by side.
#   ui.sh                 all of them, four at a time
#   ui.sh files paint     only these
# Pictures and logs land in /src/shots. "FAST=1" leaves the memory checker out.
[ "$FAST" ] && C="-O2 -g" || C="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -static-libasan -static-libubsan"
make -s -j"$(nproc)" -C /src/ui OUT="/work/ui${FAST:+fast}/zigui" CFLAGS="$C -Wall -Wextra" 2>&1 | grep -E 'error|warning' && exit 1
bash /src/build/03-compose.sh | tail -1; cp "/work/ui${FAST:+fast}/zigui" /work/custom/usr/local/bin/zigui
[ $# = 0 ] && for f in /src/tests/*.steps; do f=${f##*/}; set -- "$@" "${f%.steps}"; done
n=60 bad=0
for t in "$@"; do
    while [ "$(jobs -rp | wc -l)" -ge "${SIDE:-4}" ]; do wait -n; done
    n=$((n + 1)); APPLINES=200 bash /src/tests/desktop.sh "/src/tests/$t.steps" "${SIZE:-1920x1080}" $n > "/src/shots/ui-$t.log" 2>&1 &
done; wait
for t in "$@"; do
    if grep -qE 'AddressSanitizer|runtime error:|overflow detected|Segmentation|ERROR|^\[[^]]*\] [^ ]*\.zs:[0-9]+:' "/src/shots/ui-$t.log"; then echo "PROBLEM in $t"; grep -aE -A12 'AddressSanitizer|runtime error:|overflow detected|Segmentation' "/src/shots/ui-$t.log" | head -30; bad=1; else echo "fine    $t"; fi
done
exit $bad
