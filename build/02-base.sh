#!/bin/bash
# Runs inside the tools folder: installs the plain Ubuntu packages into /work/base.
set -euo pipefail
rm -rf /work/base; mkdir -p /work/debs /etc/apt/keyrings
# Firefox comes straight from Mozilla. Their key must be the published one.
K=/etc/apt/keyrings/packages.mozilla.org.asc
curl -fsSL https://packages.mozilla.org/apt/repo-signing-key.gpg -o $K
gpg -q --show-keys --with-colons $K 2>/dev/null | grep -q '^fpr:*35BAA0B33E9EB396F59CA838C0BA5CE6DC6315A3:' || { echo "Mozilla's key is not the expected one, stopping."; exit 1; }
cat > /work/ubuntu.sources <<'S'
Types: deb
URIs: http://archive.ubuntu.com/ubuntu/
Suites: resolute resolute-updates resolute-security
Components: main restricted universe multiverse
Signed-By: /usr/share/keyrings/ubuntu-archive-keyring.gpg
S
cat > /work/mozilla.sources <<'S'
Types: deb
URIs: https://packages.mozilla.org/apt
Suites: mozilla
Components: main
Signed-By: /etc/apt/keyrings/packages.mozilla.org.asc
S
printf 'Package: *\nPin: origin packages.mozilla.org\nPin-Priority: 1000\n' > /work/mozilla.pref
ALL=$(sed 's/#.*//' /src/build/packages.txt)
# NVIDIA's packages need the rest to be fully set up first, so they go in second.
NV=$(tr -s ' ' '\n' <<<"$ALL" | grep nvidia | grep -v firmware | tr '\n' ' ')
P=$(tr -s ' ' '\n' <<<"$ALL" | grep -vE '^$' | grep -vxF "$(tr -s ' ' '\n' <<<"$NV" | grep .)" | paste -sd,)
mmdebstrap --mode=root --variant=minbase --architectures=amd64 --include="$P" \
  --aptopt='APT::Install-Recommends "false"' --aptopt='Acquire::Retries "5"' --aptopt='Acquire::Languages "none"' \
  --dpkgopt='path-exclude=/usr/share/man/*' --dpkgopt='path-exclude=/usr/share/doc/*' \
  --dpkgopt='path-include=/usr/share/doc/*/copyright' --dpkgopt='path-exclude=/usr/share/locale/*' \
  --dpkgopt='path-include=/usr/share/locale/locale.alias' --dpkgopt='path-exclude=/usr/share/info/*' \
  --skip=essential/unlink \
  --setup-hook='mkdir -p "$1/var/cache/apt/archives" "$1/etc/apt/keyrings" "$1/etc/apt/preferences.d" "$1/etc/apt/sources.list.d"' \
  --setup-hook='cp /etc/apt/keyrings/packages.mozilla.org.asc "$1/etc/apt/keyrings/"' \
  --setup-hook='cp /work/mozilla.sources "$1/etc/apt/sources.list.d/"; cp /work/mozilla.pref "$1/etc/apt/preferences.d/mozilla"' \
  --setup-hook='sync-in /work/debs /var/cache/apt/archives' \
  --customize-hook='echo update_initramfs=no > "$1/etc/initramfs-tools/update-initramfs.conf"' \
  --customize-hook="chroot \"\$1\" apt-get install -y $NV" \
  --customize-hook='sync-out /var/cache/apt/archives /work/debs' \
  resolute /work/base /work/ubuntu.sources > /work/base.log 2>&1 || { tail -40 /work/base.log; exit 1; }
du -sh /work/base /work/debs
chroot /work/base dpkg-query -W -f '${binary:Package} ${Version}\n' | wc -l
echo "base ready"
