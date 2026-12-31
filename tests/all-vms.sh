#!/bin/bash
# Runs the virtual PC tests, at most three side by side, and puts what each one said in /src/shots/vm-*.log
#   all-vms.sh              all of them
#   all-vms.sh use web      only these.   matrix:PC=big-4k and modes:MODE=test pick a variant
all="setup people devices use ark save caravan wifi cd web fat bios first safe two battery cut protect modes:MODE=test modes:MODE=recovery
 matrix:PC=old-bios matrix:PC=uefi-virtio matrix:PC=server-parts matrix:PC=big-4k matrix:PC=small matrix:PC=no-net"
BAD='Traceback|NO SHELL|NO DESKTOP|FROZEN|CHANGED !!!|DID NOT|no answer|DOES NOT WORK|NOTHING IS SAVED'
main() {
    for t in ${*:-$all}; do
        while [ "$(jobs -rp | wc -l)" -ge "${SIDE:-3}" ]; do wait -n; done
        IFS=: read -r n e <<< "$t"
        { s=$SECONDS log=/src/shots/vm-$n${e:+-${e#*=}}.log
          env ${e:-A=1} python3 /src/tests/vm.py /src/tests/vm_$n.py > "$log" 2>&1 && ! grep -qE "$BAD" "$log" && r=fine || r=PROBLEM
          echo "$r  $t, $((SECONDS - s)) s"; [ $r = fine ] || grep -nE "$BAD" "$log" | cut -c1-160 | head -4; } &
        sleep 1
    done
    wait
}
main "$@"; exit              # in a function, so that this file can be changed while it runs
