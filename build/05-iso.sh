#!/bin/bash
# Wraps everything into one file that starts from a USB stick or a disc, on old (BIOS) and new (UEFI, Secure Boot) PCs.
set -e
rm -rf /work/iso/boot
OUT=${1:-/work/ziggurat.iso}; I=/work/iso; P=/work/peek
bash /src/build/mount-root.sh
mkdir -p $I/{.disk,boot/grub/{i386-pc,theme},EFI/boot,ziggurat}
echo 'ZigguratOS 1.0' > $I/.disk/info
KVER=$(sed -n 's/.*linux-image-\([0-9][^ ]*\).*/\1/p' /src/build/packages.txt)
cp /work/root/boot/vmlinuz-$KVER $I/ziggurat/vmlinuz
cp /src/boot/grub.cfg $I/boot/grub/grub.cfg
[ -s /work/grubtheme/back.png ] || python3 /src/theme/mkgrub.py /work/grubtheme
cp /work/grubtheme/*.png /src/boot/theme.txt $I/boot/grub/theme/
# signed start-up files: Microsoft -> Ubuntu's shim -> Ubuntu's GRUB -> Ubuntu's kernel
cp $P/shim-signed/usr/lib/shim/${SHIM:-shimx64.efi.signed.latest} $I/EFI/boot/bootx64.efi
cp $P/grub-efi-amd64-signed/usr/lib/grub/x86_64-efi-signed/gcdx64.efi.signed $I/EFI/boot/grubx64.efi
cp $P/shim-signed/usr/lib/shim/mmx64.efi $I/EFI/boot/mmx64.efi
rm -f /work/efi.img; mkfs.vfat -n ZIGEFI -C /work/efi.img 8192 >/dev/null
mmd -i /work/efi.img ::/EFI ::/EFI/boot; mcopy -i /work/efi.img $I/EFI/boot/*.efi ::/EFI/boot/
# old PCs
cp /usr/lib/grub/i386-pc/*.{mod,lst} $I/boot/grub/i386-pc/
grub-mkimage -O i386-pc-eltorito -p /boot/grub -o $I/boot/grub/i386-pc/eltorito.img biosdisk iso9660 part_gpt part_msdos search configfile normal
[ -f $I/boot/grub/unicode.pf2 ] || { mkdir -p $I/boot/grub/fonts; cp /usr/share/grub/unicode.pf2 $I/boot/grub/fonts/unicode.pf2; }
rm -f $OUT
xorriso -as mkisofs -quiet -r -J -joliet-long -V ZIGGURATOS -o $OUT \
  --grub2-mbr /usr/lib/grub/i386-pc/boot_hybrid.img -partition_offset 16 --mbr-force-bootable \
  -append_partition 2 28732ac11ff8d211ba4b00a0c93ec93b /work/efi.img -appended_part_as_gpt -iso_mbr_part_type a2a0d0ebe5b9334487c068b6b72699c7 \
  -c /boot/boot.catalog -b /boot/grub/i386-pc/eltorito.img -no-emul-boot -boot-load-size 4 -boot-info-table --grub2-boot-info \
  -eltorito-alt-boot -e '--interval:appended_partition_2:::' -no-emul-boot $I 2>&1 | grep -v '^xorriso : NOTE' || true
ls -la $OUT; sfdisk -l $OUT 2>/dev/null | tail -5
