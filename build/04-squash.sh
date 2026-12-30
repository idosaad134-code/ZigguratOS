#!/bin/bash
# Packs the system into one compressed file. "fast" is for tests, "best" for the finished stick.
set -e
bash /src/build/mount-root.sh
mkdir -p /work/iso/ziggurat; cd /work
case ${1:-fast} in fast) level=3 ;; *) level=19 ;; esac
rm -f /work/iso/ziggurat/system.squashfs
mksquashfs /work/root /work/iso/ziggurat/system.squashfs -noappend -comp zstd -Xcompression-level $level -b 256K -no-progress -quiet \
  -wildcards -e 'proc/*' 'sys/*' 'dev/*' 'run/*' 'tmp/*' 'boot/initrd*' 'boot/System.map*' 'boot/vmlinuz*'
ls -la /work/iso/ziggurat/system.squashfs
