# An older PC without UEFI, twice: the first start changes the stick's layout, the second must still work.
v = VM('bios', firmware='bios', mem=1500)
time.sleep(5); v.shot('b1-menu'); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    v.sh('[ -d /sys/firmware/efi ] && echo UEFI || echo BIOS; findmnt -no SOURCE /run/ziggurat/save; od -An -tx1 -j446 -N66 /dev/sda; echo mark > /home/user/mark; sync')
    v.sh('systemctl reboot', timeout=1, quiet=True); time.sleep(12); v.shot('b3-second-menu'); v.key('ret')
    if v.wait_shell() and v.wait_desktop():
        v.sh('cat /home/user/mark /run/ziggurat/nosave; systemctl --failed --no-legend')
v.stop()
