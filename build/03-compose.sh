#!/bin/bash
# Runs inside the tools folder. Takes the plain system in /work/base, adds everything that makes it ZigguratOS.
# The result is /work/custom (changes) on top of /work/base; see mount-root.sh.
set -euo pipefail
. /src/build/settings.sh
if [ -f /src/build/settings.local.sh ]; then . /src/build/settings.local.sh; fi
umount -R /work/root 2>/dev/null || true
rm -rf /work/custom /work/ovl-work; mkdir -p /work/custom /work/ovl-work /work/root
bash /src/build/mount-root.sh
R=/work/root
in_root() { bash /src/build/in-root.sh $R "$@"; }

make -s -j$(nproc) -C /src/ui OUT=/work/zigui CFLAGS="-O2 -Wall -Wextra"; strip -o /work/zigui.small /work/zigui
make -s -C /src/fs OUT=/work/tabletfs CFLAGS="-O2 -Wall -Wextra -s"
rm -rf /work/theme; python3 -W ignore /src/theme/mktheme.py /work/theme >/dev/null

# --- files from the project (Windows folders lose the permissions, so set them here)
rm -rf /work/files; cp -r --no-preserve=mode,ownership /src/overlay /work/files
cp -a /work/theme/. /work/files/
find /work/files -type d -exec chmod 755 {} +; find /work/files -type f -exec chmod 644 {} +
install -m755 /work/zigui.small /work/files/usr/local/bin/zigui; ln -sf zigui /work/files/usr/local/bin/zs; install -m755 /work/tabletfs /work/files/usr/local/bin/tabletfs
chmod 755 /work/files/usr/local/bin/* /work/files/usr/local/lib/ziggurat/* /work/files/etc/initramfs-tools/hooks/* /work/files/etc/initramfs-tools/scripts/init-top/*
chmod 440 /work/files/etc/sudoers.d/user; chmod 644 /work/files/usr/local/lib/ziggurat/frame
python3 /src/theme/mkuruk.py /work/files/usr/local/share/fonts/Uruk.ttf
python3 /src/theme/mksound.py /work/files/usr/local/share/ziggurat/sounds
cp -a --no-preserve=ownership /work/files/etc /work/files/usr $R/
head -c 16 /dev/urandom | od -An -tx1 | tr -d ' \n' > $R/etc/ziggurat-id

# --- the user
in_root useradd -M -u 1000 -s /bin/bash -G sudo,audio,video,input,render,plugdev,adm user
in_root passwd -d user >/dev/null
mkdir -p $R/home/user; cp -a --no-preserve=ownership /work/files/home/user/. $R/home/user/
mkdir -p $R/home/user/{Desktop,Documents,Downloads,Music,Pictures,Videos} $R/var/lib/ziggurat
in_root chown -R user:user /home/user; chmod 750 $R/home/user
# more people get the same start
rm -rf $R/etc/skel; mkdir -p $R/etc/skel; cp -a --no-preserve=ownership $R/home/user/. $R/etc/skel/; in_root chown -R root:root /etc/skel

rm -f $R/start.html; cp $R/usr/local/share/ziggurat/start/index.html $R/start.html; chmod 644 $R/start.html

# --- identity, time, language
cat > $R/usr/lib/os-release <<'S'
PRETTY_NAME="ZigguratOS 2.0 (Uruk)"
NAME="ZigguratOS"
VERSION_ID="26.04"
VERSION="2.0 Uruk (built from Ubuntu 26.04 LTS packages)"
VERSION_CODENAME=resolute
ID=ziggurat
ID_LIKE="ubuntu debian"
UBUNTU_CODENAME=resolute
LOGO=ziggurat-web
S
ln -sf /usr/share/zoneinfo/$TIMEZONE $R/etc/localtime; echo $TIMEZONE > $R/etc/timezone
echo "$KEYBOARDS" > $R/etc/ziggurat-keyboards
echo 'LANG=C.UTF-8' > $R/etc/default/locale
ln -sf ../run/systemd/resolve/stub-resolv.conf $R/etc/resolv.conf

# --- services: nothing that scans, trims or updates on its own
in_root systemctl -q disable fstrim.timer e2scrub_all.timer e2scrub_reap.service apt-daily.timer apt-daily-upgrade.timer motd-news.timer \
  dpkg-db-backup.timer NetworkManager-wait-online.service console-setup.service keyboard-setup.service setvtrgb.service nvidia-powerd.service 2>&1 | grep -v '^Removed' || true
# the start-up font stays: other fonts have fewer background colours
ln -sf /dev/null $R/etc/udev/rules.d/90-vconsole.rules; ln -sf /dev/null $R/etc/udev/rules.d/90-console-setup.rules; in_root systemctl -q mask systemd-vconsole-setup.service console-setup.service keyboard-setup.service 2>/dev/null || true
in_root systemctl -q mask fstrim.service systemd-networkd.service systemd-networkd-wait-online.service 2>/dev/null || true
# leave the PC's security chip alone
in_root systemctl -q mask systemd-tpm2-setup.service systemd-tpm2-setup-early.service systemd-pcrmachine.service systemd-pcrphase.service systemd-pcrphase-sysinit.service systemd-pcrnvdone.service 2>/dev/null || true
in_root systemctl -q enable net-check.service greetd.service ziggurat-recovery.service ziggurat-test.service ziggurat-firewall.service
in_root systemctl -q disable getty@tty1.service nftables.service smartmontools.service 2>/dev/null || true
in_root systemctl -q set-default graphical.target
in_root bash -c 'dpkg-query -W -f "\${Package}\n" | grep -E "^(linux-image|linux-modules|linux-main|nvidia|libnvidia|xserver-xorg-video-nvidia)" | xargs apt-mark hold' >/dev/null

ln -sf /etc/apparmor.d/firefox $R/etc/apparmor.d/disable/firefox

# Files: Enter opens anything mc has no better idea for
python3 - $R/etc/mc/mc.ext.ini <<'P'
import re, sys
p = sys.argv[1]; s = open(p, encoding='utf-8').read()
s, n = re.subn(r'(?m)(^\[Default\]\n(?:#.*\n|\n)*)(?:Open=.*\n)?', r'\1Open=(/usr/local/bin/open-file %p >/dev/null 2>&1 &)\n', s)
assert n == 1, 'mc.ext.ini looks different'
open(p, 'w', encoding='utf-8').write(s)
P

# --- caches
in_root fc-cache -f
in_root gtk-update-icon-cache -q /usr/share/icons/hicolor 2>/dev/null || true
in_root update-desktop-database -q /usr/local/share/applications /usr/share/applications 2>/dev/null || true
for d in xterm uxterm debian-xterm debian-uxterm mcedit micro mc; do f=$R/usr/share/applications/$d.desktop; [ -e $f ] && echo 'NoDisplay=true' >> $f; done

echo 'update_initramfs=no' > $R/etc/initramfs-tools/update-initramfs.conf

# --- tidy up
rm -f $R/usr/sbin/policy-rc.d $R/var/cache/apt/archives/*.deb $R/var/cache/apt/*.bin $R/var/log/*.log $R/var/log/apt/* $R/var/cache/debconf/*-old $R/var/lib/dpkg/*-old
rm -rf $R/var/lib/apt/lists/* $R/tmp/* $R/var/tmp/* $R/root/.cache
touch $R/usr; in_root /usr/lib/systemd/systemd-update-done || true
: > $R/etc/machine-id; mkdir -p $R/var/log/journal
echo "system put together"
