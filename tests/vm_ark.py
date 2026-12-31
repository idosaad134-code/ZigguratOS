# A backup on a USB stick, then a disaster, then everything comes back.
v = VM('ark', mem=1700)
time.sleep(6); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    v.ready(); v.user('mkdir -p ~/Documents/deep/er; echo "my novel" > ~/Documents/deep/er/novel.txt; head -c 20M /dev/urandom > ~/Pictures/big.bin; sha256sum ~/Pictures/big.bin > ~/sum; zigui conf set theme night')
    v.plug('SAFE', mb=600); v.app('ark', 2); v.shot('r1-ark')
    v.user('ark backup ~/USB/SAFE all; ls -la ~/USB/SAFE; touch ~/USB/SAFE/.ziggurat-ark')
    v.user('rm -rf ~/Documents ~/Pictures ~/.config/ziggurat; ark restore ~/USB/SAFE/Ark-*.tar.zst; cat ~/Documents/deep/er/novel.txt; sha256sum -c ~/sum; zigui conf get theme')
    v.user('ark restore ~/USB/SAFE/Ark-*.tar.zst "$HOME/From the ark" >/dev/null; ls "$HOME/From the ark"; echo damaged | dd of=$(ls ~/USB/SAFE/Ark-*.zst) bs=1 seek=3000000 conv=notrunc 2>/dev/null; ark restore ~/USB/SAFE/Ark-*.tar.zst /tmp/x; echo answer $?')
    v.key('esc'); v.user('rm ~/USB/SAFE/Ark*; sync'); v.qmp('device_del', id='dsafe'); time.sleep(2.5); v.qmp('device_add', driver='usb-storage', id='dsafe2', bus='xhci.0', drive='nsafe', removable=True); time.sleep(14)
    v.shot('r2-by-itself'); v.user('ls ~/USB/SAFE; tail -2 ~/.local/share/ziggurat/messages')
v.stop()
