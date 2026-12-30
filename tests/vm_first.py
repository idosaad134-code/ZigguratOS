# UEFI with Secure Boot on, from a USB stick, next to a pretend Windows disk.
v = VM('first')
time.sleep(6); v.shot('v1-menu'); v.key('ret'); time.sleep(3.5); v.shot('v2-starting')
if v.wait_shell() and v.wait_desktop():
    time.sleep(4); v.shot('v3-desktop'); v.alive()
    v.key('meta_l'); time.sleep(0.8); v.shot('v4-menu'); v.key('f2'); time.sleep(2); v.shot('v5-files'); v.key('f10'); time.sleep(0.8); v.shot('v6-after-f10')
    v.sh('systemctl --failed --no-legend; journalctl -b -p err --no-pager | tail -8; systemd-analyze')
v.stop()
