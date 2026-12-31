# UEFI with Secure Boot on, from a USB stick, next to a pretend Windows disk: the very first start.
v = VM('first')
time.sleep(6); v.shot('v1-menu'); v.key('ret')
for i in range(5):
    time.sleep(0.8); v.shot('v2-start%d' % i)
if v.wait_shell() and v.wait_desktop():
    time.sleep(4); v.shot('v3-welcome'); v.alive(); v.key('esc'); time.sleep(0.8)
    v.key('meta_l'); time.sleep(0.8); v.shot('v4-menu'); v.type('scr'); time.sleep(0.8); v.key('ret'); time.sleep(1.5); v.shot('v5-scribe')
    v.sh('systemctl --failed --no-legend; journalctl -b -p err --no-pager | tail -12 | cut -c1-170; systemd-analyze | head -2; nft list ruleset | head -5; loginctl list-sessions --no-legend; cat /var/log/ziggurat-crashes; free -m | sed -n 2p')
    v.user('tail -5 ~/.local/share/ziggurat/desktop.log; pactl info | grep "Default Sink"')
v.stop()
