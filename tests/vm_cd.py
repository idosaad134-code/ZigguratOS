# From a disc (also how VirtualBox starts it), without anywhere to save.
v = VM('cd', firmware='uefi', media='cd', sound='hda')
time.sleep(6); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    v.ready(); v.shot('c1-desktop')
    v.sh('cat /run/ziggurat/disk /run/ziggurat/nosave; findmnt -no FSTYPE /run/ziggurat/save; systemctl --failed --no-legend')
    v.key('ctrl+alt+delete'); time.sleep(1); v.key('ret'); time.sleep(1.3); v.shot('c2-off')
    v.wait_off()
v.stop()
