#!/bin/bash
# TabletFS next to a normal folder: both get the same random changes and must stay the same. Then crashes, damage and time travel.
T=${1:-/work/tabletfs}; W=$(mktemp -d); cd "$W" || exit 1; mkdir m n old; fail=0
ok() { if eval "$2"; then echo "ok    $1"; else echo "WRONG $1"; fail=1; fi; }
up() { "$T" mount s.tab m "$@" && for _ in $(seq 50); do mountpoint -q m && return; sleep 0.05; done; echo "could not mount"; exit 1; }
down() { fusermount3 -u m; for _ in $(seq 50); do pgrep -f "$T mount s.tab m" >/dev/null || return; sleep 0.05; done; }
"$T" make s.tab; up; RANDOM=7
both() { (cd m && eval "$1") >/dev/null 2>&1; local a=$?; (cd n && eval "$1") >/dev/null 2>&1; local b=$?; [ $a = $b ] || { echo "WRONG different answers ($a, $b) to: $1"; fail=1; }; }
for i in $(seq 260); do
    f=f$((RANDOM % 12)) g=f$((RANDOM % 12)) d=d$((RANDOM % 4)); head -c $((RANDOM % 90000)) /dev/urandom > data
    case $((RANDOM % 12)) in
    0|1) both "cat ../data > $f" ;; 2) both "cat ../data >> $d/$f" ;; 3) both "mkdir $d" ;; 4) both "mv $f $d/$g" ;; 5) both "rm $f" ;;
    6) both "dd if=../data of=$f bs=1000 seek=$((RANDOM % 60)) conv=notrunc" ;; 7) both "truncate -s $((RANDOM * 3)) $f" ;; 8) both "mv $f $g" ;;
    9) both "chmod $((RANDOM % 7 + 1))44 $f" ;; 10) both "ln -s $g link$((RANDOM % 5))" ;; 11) both "rmdir $d" ;;
    esac
done
size() { sed 's/ d [0-9]* / d 0 /'; }; same() { diff -r --no-dereference m n >/dev/null && [ "$(cd m && find . -printf '%P %y %s %m\n' | size | sort)" = "$(cd n && find . -printf '%P %y %s %m\n' | size | sort)" ]; }
ok "260 random changes give the same files as a normal folder ($(find n -type f | wc -l) files)" same
down; up; ok "still the same after closing and opening" same; down
ok "every checksum is right" '"$T" check s.tab | grep -q " 0 are damaged"'
# time travel
up; echo "first version" > m/letter; sleep 2.2; t=$(date '+%F %T'); sleep 1.2; echo "second version, much longer" > m/letter; rm -rf m/d1; down
"$T" mount s.tab old "$t"; ok "the past can be read" '[ "$(cat old/letter)" = "first version" ]'; ok "the past can't be changed" '! (echo x > old/letter) 2>/dev/null'; fusermount3 -u old; sleep 0.3
ok "the history of one file" '[ "$("$T" history s.tab /letter | grep -c written)" -ge 2 ]'
# a crash in the middle of writing: the end of the shelf is missing
up; echo safe > m/before; sync m/before; head -c 300000 /dev/urandom > m/during; down; cp s.tab whole.tab; truncate -s $(($(stat -c%s s.tab) - 150001)) s.tab
up; ok "after a crash the older files are there" '[ "$(cat m/before)" = safe ] && [ "$(cat m/letter)" = "second version, much longer" ]'; echo again > m/after; ok "and it can be written again" '[ "$(cat m/after)" = again ]'; down
ok "nothing damaged is left" '"$T" check s.tab | grep -q " 0 are damaged"'
# one flipped bit
cp whole.tab s.tab; o=$(grep -abo "second version" s.tab | tail -1 | cut -d: -f1); printf X | dd of=s.tab bs=1 seek="$o" conv=notrunc 2>/dev/null
ok "a flipped bit is found" '"$T" check s.tab | grep -q "damaged: a piece of /letter"'; up; ok "and never shown as if it were right" '! cat m/letter 2>/dev/null'; ok "other files still work" '[ "$(cat m/before)" = safe ]'; down
cp whole.tab s.tab; up; find m -type f -exec sha256sum {} + | sort > a; down; "$T" compact s.tab; up; find m -type f -exec sha256sum {} + | sort > b; ok "compacting keeps every file" 'cmp -s a b'; down
up; s=$(date +%s%N); dd if=/dev/zero of=m/big bs=1M count=200 2>/dev/null; e=$(date +%s%N); cat m/big > /dev/null; f=$(date +%s%N); echo "speed: writing $((200000000000 / ((e - s) / 1000 + 1) / 1000)) MB/s, reading $((200000000000 / ((f - e) / 1000 + 1) / 1000)) MB/s"; down
cd /; rm -rf "$W"; exit $fail
