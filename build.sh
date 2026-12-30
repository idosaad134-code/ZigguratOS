#!/bin/bash
# Builds ZigguratOS.iso from nothing.   ./build.sh [best|fast]
# The first time it downloads about 1.5 GB and needs roughly 15 GB of space. After that a build takes a minute or two.
set -e
cd "$(dirname "$(realpath "$0")")"
B=${ZIGGURAT_BUILD:-/opt/ziggurat-build}
have() { ./run.sh --host test -e "$1"; }
have $B/tools/usr/bin/apt-get || { echo "1/4  making the build folder"; ./run.sh --host bash build/00-tools.sh; }
have $B/work/peek/shim-signed || { echo "2/4  getting the build tools"; ./run.sh bash /src/build/01-install-tools.sh; }
have $B/work/base/usr/bin/firefox || { echo "3/4  getting Linux, the drivers and Firefox"; ./run.sh bash /src/build/02-base.sh; }
echo "4/4  putting ZigguratOS together"
./run.sh bash /src/build/all.sh "${1:-best}" /work/ziggurat.iso
./run.sh cp /work/ziggurat.iso /src/ZigguratOS.iso
echo "Ready: $PWD/ZigguratOS.iso"
