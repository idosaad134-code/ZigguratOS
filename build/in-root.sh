#!/bin/bash
# Runs a command inside a system folder: in-root.sh <folder> <command...>   (call it inside the tools folder)
R=$1; shift
mountpoint -q $R/proc || mount -t proc proc $R/proc
mountpoint -q $R/sys || mount --rbind /sys $R/sys
mountpoint -q $R/dev || mount --rbind /dev $R/dev
mountpoint -q $R/run || mount -t tmpfs tmpfs $R/run
[ -L $R/etc/resolv.conf ] || cp /etc/resolv.conf $R/etc/resolv.conf 2>/dev/null
exec chroot $R /usr/bin/env -i HOME=/root PATH=/usr/sbin:/usr/bin:/sbin:/bin LC_ALL=C.UTF-8 DEBIAN_FRONTEND=noninteractive "$@"
