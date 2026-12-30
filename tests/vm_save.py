# Files, settings and the WiFi password must survive a restart. Also: turning off, and a pulled-out stick.
v = VM('save')
time.sleep(4.5); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    v.user('echo "remember me" > ~/Documents/kept.txt; mkdir -p ~/Music/album; cp /usr/local/share/ziggurat/test.wav ~/Music/album/')
    v.sh('nmcli con add type wifi ifname "*" con-name TestNet ssid TestNet wifi-sec.key-mgmt wpa-psk wifi-sec.psk sunflower9 >/dev/null; nmcli -t -f NAME con show')
    v.key('meta_l'); time.sleep(1); v.key('f10'); time.sleep(0.8); v.key('right'); time.sleep(0.2); v.key('ret')    # Restart, from the menu
    t = time.time(); time.sleep(9); v.shot('e1-menu-again'); v.key('ret')
    if v.wait_shell() and v.wait_desktop():
        v.sh('cat /home/user/Documents/kept.txt; ls /home/user/Music/album; nmcli -t -f NAME con show; findmnt -no SOURCE,FSTYPE,SIZE,AVAIL /run/ziggurat/save; cat /run/ziggurat/nosave')
        v.user('echo "written just before the plug was pulled" > ~/Documents/pulled.txt; sync')
        v.qmp('system_reset'); time.sleep(4.5); v.key('ret')                                                        # like cutting the power
        if v.wait_shell() and v.wait_desktop():
            v.sh('cat /home/user/Documents/kept.txt /home/user/Documents/pulled.txt; systemctl --failed --no-legend')
            v.sh('systemctl poweroff', timeout=1, quiet=True); v.wait_off()
v.stop()
