# A stranger's first minutes: the hint, "setup", another time zone and two keyboards.
v = VM('setup')
time.sleep(6); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    time.sleep(3); v.shot('s1-first'); v.sh('timedatectl show -p Timezone --value; cat /etc/ziggurat-keyboards; ls /home/user/.config')
    v.type('setup\n'); time.sleep(1); v.type('germ\n'); time.sleep(0.6); v.type('1\n'); time.sleep(1.2)
    v.type('russian\n'); time.sleep(0.6); v.type('1\n'); time.sleep(0.6); v.type('zzz\n'); time.sleep(0.5); v.type('german\n'); time.sleep(0.6); v.shot('s2-setup'); v.type('1\n'); time.sleep(0.5); v.type('\n'); time.sleep(2.5); v.shot('s3-done')
    v.sh('timedatectl show -p Timezone --value; cat /home/user/.config/keyboards; date'); v.user('setxkbmap -query | grep layout')
    v.sh('systemctl reboot', timeout=1, quiet=True); time.sleep(11); v.key('ret')
    if v.wait_shell() and v.wait_desktop():
        time.sleep(3); v.shot('s4-after'); v.sh('timedatectl show -p Timezone --value'); v.user('setxkbmap -query | grep layout')
v.stop()
