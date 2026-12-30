apt-get install -y --no-install-recommends sbsigntool >/dev/null 2>&1
cd /work/peek/shim-signed/usr/lib/shim; for f in shimx64.efi.signed.latest shimx64.efi.dualsigned shimx64.efi.signed.previous; do echo "== $f $(stat -c%s $f)"; sbverify --list $f 2>/dev/null | grep -E 'signature|issuer' ; done
sbverify --list /work/peek/grub-efi-amd64-signed/usr/lib/grub/x86_64-efi-signed/gcdx64.efi.signed | grep -m2 subject
strings /usr/share/grub/unicode.pf2 | head -5
