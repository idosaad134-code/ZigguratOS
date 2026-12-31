#!/bin/bash
# Runs inside the tools folder: compilers, image makers, emulator, and what the app tests need.
set -euo pipefail
mkdir -p /work
apt-get update > /dev/null
apt-get install -y --no-install-recommends \
  mmdebstrap squashfs-tools xorriso mtools dosfstools fdisk zstd xz-utils ca-certificates curl gnupg file less socat \
  grub-common grub-pc-bin grub-efi-amd64-bin \
  gcc libc6-dev make pkg-config libx11-dev libxext-dev libxrandr-dev libxkbcommon-dev libxss-dev libxtst-dev \
  libimlib2-dev libpam0g-dev libdbus-1-dev libfuse3-dev fuse3 \
  python3 python3-pil python3-fonttools fonts-pc \
  xvfb xdotool x11-utils x11-xserver-utils xauth imagemagick xterm feh wmctrl dbus-x11 xfwm4 xfconf \
  qemu-system-x86 qemu-utils ovmf ffmpeg sbsigntool > /work/tools-install.log 2>&1
mkdir -p /work/peek && cd /work/peek
apt-get download shim-signed grub-efi-amd64-signed >/dev/null 2>&1
for d in *.deb; do dpkg-deb -x "$d" "${d%%_*}"; done
echo "tools ready"
