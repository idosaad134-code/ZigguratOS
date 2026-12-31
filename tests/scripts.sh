#!/bin/bash
# Looks for mistakes in all shell scripts.
cd "$(dirname "$(realpath "$0")")/.." || exit 1
mapfile -t f < <(grep -lE '^#!/bin/(ba)?sh' -r overlay/usr/local/bin overlay/usr/local/lib/ziggurat build tests market/build.sh build.sh run.sh)
shellcheck -S warning -e SC1090,SC1091,SC2034,SC2154,SC2155,SC2164,SC2086,SC2046,SC2164,SC2207,SC2144,SC2188,SC2035,SC1007,SC2048,SC2120,SC2206 "${f[@]}" || exit 1
for s in overlay/etc/initramfs-tools/scripts/ziggurat overlay/etc/initramfs-tools/scripts/init-top/ziggurat-banner overlay/etc/initramfs-tools/hooks/ziggurat; do sh -n "$s" || exit 1; done
echo "${#f[@]} scripts are fine"
