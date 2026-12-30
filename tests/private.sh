#!/bin/bash
# Looks for anything personal inside the finished system file before it is shared. Extra words to look for can be given.
cd /tmp; mkdir -p i; mount -o ro,loop /work/ziggurat.iso i; unsquashfs -q -n -d s i/ziggurat/system.squashfs etc home root var usr/local start.html >/dev/null 2>&1; umount i
words=$(IFS='|'; echo "$*"); echo "files checked: $(find s -type f | wc -l)"
grep -rIlE "$words" s 2>/dev/null | head -10; echo "files naming any of the words: $(grep -rIlE "$words" s 2>/dev/null | wc -l)"
echo "machine id: $(stat -c%s s/etc/machine-id) bytes   time zone: $(readlink s/etc/localtime)   keyboards: $(cat s/etc/ziggurat-keyboards)"
echo "saved networks: $(find s/etc/NetworkManager/system-connections s/etc/netplan -type f 2>/dev/null | wc -l)   logs: $(find s/var/log -type f | wc -l)   shell history: $(find s/home s/root -name '*history*' | wc -l)"
ls -A s/home/user | tr '\n' ' '; echo
