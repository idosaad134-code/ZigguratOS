# The "safe graphics" line of the boot menu: no graphics driver at all, just the picture the PC's firmware set up.
v = VM('safe')
time.sleep(6); v.key('down'); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    time.sleep(4); v.shot('g1-desktop'); v.alive()
    v.sh('ls -l /sys/class/drm | grep -o "card[0-9]* .*"; cat /sys/class/drm/card*/device/driver/module/refcnt 2>/dev/null; dmesg | grep -iE "simpledrm|simple-framebuffer" | tail -3; systemctl --failed --no-legend')
    v.user('snake & sleep 1.5'); v.key('right'); time.sleep(0.8); v.shot('g2-snake')
v.stop()
