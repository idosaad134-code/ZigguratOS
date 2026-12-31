# A stranger's first minutes: the welcome tour, another time zone, two keyboards, another look.
v = VM('setup')
time.sleep(6); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    time.sleep(3.5); v.shot('s1-first'); v.sh('timedatectl show -p Timezone --value; cat /etc/ziggurat-keyboards')
    v.key('ret'); time.sleep(0.8); v.mouse(140, 243); time.sleep(3); v.type('berl'); time.sleep(0.8); v.shot('s2-city'); v.key('ret'); time.sleep(2.5)
    v.mouse(140, 387); time.sleep(2); v.type('german'); time.sleep(0.6); v.shot('s3-keyboard'); v.key('ret'); time.sleep(0.8); v.key('right', 'ret'); time.sleep(1); v.type('russ'); time.sleep(0.6); v.key('ret'); time.sleep(0.8); v.key('ret'); time.sleep(1.5); v.shot('s4-both')
    v.sh('timedatectl show -p Timezone --value; cat /home/user/.config/keyboards; date'); v.user('setxkbmap -query | grep layout')
    for i in range(5): v.key('ret'); time.sleep(0.7)
    v.buf = ''; v.sh('ls /home/user/.config/ziggurat-setup-done; systemctl reboot', timeout=2); v.again()
    if v.wait_shell() and v.wait_desktop():
        time.sleep(4); v.shot('s5-after'); v.sh('timedatectl show -p Timezone --value'); v.user('setxkbmap -query | grep layout')
v.stop()
