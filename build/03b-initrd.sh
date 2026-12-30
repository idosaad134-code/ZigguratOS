#!/bin/bash
# Makes the small system that runs first, from memory. Only redone when something in it changed.
set -e
KVER=$(sed -n 's/.*linux-image-\([0-9][^ ]*\).*/\1/p' /src/build/packages.txt); R=/work/root
bash /src/build/mount-root.sh
SUM=$(cat /src/overlay/etc/initramfs-tools/{scripts/ziggurat,scripts/init-top/ziggurat-banner,hooks/ziggurat,conf.d/ziggurat} | sha256sum | cut -c1-32)
if [ ! -s /work/initrd-$SUM ]; then
  bash /src/build/in-root.sh $R env TMPDIR=/tmp mkinitramfs -o /tmp/initrd $KVER 2>&1 | grep -vi 'possible missing firmware' || true
  rm -f /work/initrd-*; mv $R/tmp/initrd /work/initrd-$SUM; cp $R/etc/ziggurat-id /work/initrd-id-$SUM
fi
mkdir -p /work/iso/ziggurat; cp /work/initrd-$SUM /work/iso/ziggurat/initrd; cp /work/initrd-id-$SUM /work/iso/ziggurat/id
