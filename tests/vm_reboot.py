v = VM('reboot', mem=1500)
time.sleep(6); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    v.sh('ls -la /usr/lib/udev/rules.d/ | grep -iE "console|vt"; cat /sys/class/graphics/fbcon/*rotate 2>/dev/null | head -1')
    v.sh('sudo -u user sudo -n /usr/local/lib/ziggurat/protect off; echo done $?; ls /run/ziggurat/save')
    v.sh('systemctl reboot; echo asked $?; sleep 2; systemctl list-jobs --no-pager | head; systemd-inhibit --list --no-pager | cat; journalctl -b --no-pager | tail -5 | cut -c1-150', timeout=12)
    time.sleep(3); v.shot('reboot-now')
v.stop()
