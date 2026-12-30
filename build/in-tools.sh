#!/bin/bash
# Runs a command inside the isolated tools folder. The project is at /src, scratch space at /work.
B=${ZIGGURAT_BUILD:-/opt/ziggurat-build}; T=$B/tools
SRC=$(cd "$(dirname "$0")/.." && pwd)
export SRC T B
exec unshare --mount --pid --fork --kill-child --propagation private bash -c '
set -e
mkdir -p $T/src $T/work
cp -L /etc/resolv.conf $T/etc/resolv.conf 2>/dev/null || true
mount --rbind /dev $T/dev; mount -t proc proc $T/proc; mount --rbind /sys $T/sys
mount -t tmpfs tmpfs $T/run; mount -t tmpfs tmpfs $T/tmp
mount --bind "$SRC" $T/src; mount --bind $B/work $T/work
exec chroot $T /usr/bin/env -i HOME=/root PATH=/usr/sbin:/usr/bin:/sbin:/bin LC_ALL=C.UTF-8 TERM=dumb DEBIAN_FRONTEND=noninteractive "$@"
' _ "$@"
