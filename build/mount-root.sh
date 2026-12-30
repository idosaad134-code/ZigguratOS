#!/bin/bash
# Shows the finished system at /work/root (base + our changes).
mountpoint -q /work/root && exit 0
mkdir -p /work/root
mount -t overlay -o lowerdir=/work/base,upperdir=/work/custom,workdir=/work/ovl-work overlay /work/root
