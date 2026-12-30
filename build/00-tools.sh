#!/bin/bash
# Makes one isolated folder with a small Ubuntu that holds all build tools.
# Nothing is installed into the Ubuntu this runs from.
set -euo pipefail
B=${ZIGGURAT_BUILD:-/opt/ziggurat-build}; T=$B/tools
mkdir -p $B/dl $B/work $T
cd $B/dl
base=https://cdimage.ubuntu.com/ubuntu-base/releases/26.04/release
curl -fsSL -O $base/SHA256SUMS -O $base/SHA256SUMS.gpg
gpgv --keyring /usr/share/keyrings/ubuntu-archive-keyring.gpg SHA256SUMS.gpg SHA256SUMS
f=$(sed -n 's/^[0-9a-f]* [ *]\(ubuntu-base-.*-base-amd64\.tar\.gz\)$/\1/p' SHA256SUMS | sort -V | tail -1)
echo "base image: $f"
[ -f "$f" ] || curl -fsSL -O $base/$f
grep -F "$f" SHA256SUMS | sha256sum -c
[ -e $T/etc/os-release ] || tar -xpf "$f" -C $T
cat > $T/etc/apt/sources.list.d/ubuntu.sources <<'S'
Types: deb
URIs: http://archive.ubuntu.com/ubuntu/
Suites: resolute resolute-updates resolute-security
Components: main universe restricted multiverse
Signed-By: /usr/share/keyrings/ubuntu-archive-keyring.gpg
S
printf '#!/bin/sh\nexit 101\n' > $T/usr/sbin/policy-rc.d; chmod +x $T/usr/sbin/policy-rc.d
echo 'APT::Install-Recommends "false"; Acquire::Retries "5"; Dpkg::Use-Pty "0";' > $T/etc/apt/apt.conf.d/99build
