# Files, settings, colours and the WiFi password must survive a restart. Also: turning off, and a pulled-out stick.
v = VM('save')
time.sleep(6); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    v.ready()
    v.user('echo "remember me" > ~/Documents/kept.txt; mkdir -p ~/Music/album; cp /usr/local/share/ziggurat/sounds/test.wav ~/Music/album/; zigui conf set theme babylon; echo "for the desktop" > ~/Desktop/note.txt')
    v.sh('nmcli con add type wifi ifname "*" con-name TestNet ssid TestNet wifi-sec.key-mgmt wpa-psk wifi-sec.psk sunflower9 >/dev/null; nmcli -t -f NAME con show')
    v.buf = ''; v.key('ctrl+alt+delete'); time.sleep(1); v.key('right'); time.sleep(0.2); v.shot('e0-off'); v.key('ret'); v.again()      # Restart, from the "Turn off" window
    if v.wait_shell() and v.wait_desktop():
        time.sleep(3); v.shot('e1-babylon')
        v.sh('cat /home/user/Documents/kept.txt; ls /home/user/Music/album; nmcli -t -f NAME con show; findmnt -no SOURCE,FSTYPE,SIZE,AVAIL /run/ziggurat/save; cat /run/ziggurat/nosave')
        v.user('echo "written just before the plug was pulled" > ~/Documents/pulled.txt; sync')
        v.buf = ''; v.qmp('system_reset'); v.again()                                                        # like cutting the power
        if v.wait_shell() and v.wait_desktop():
            v.sh('cat /home/user/Documents/kept.txt /home/user/Documents/pulled.txt; systemctl --failed --no-legend')
            v.sh('systemctl poweroff', timeout=1, quiet=True); v.wait_off()
v.stop()
