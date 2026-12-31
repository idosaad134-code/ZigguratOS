# Several people: a new person with a password, the login screen, a wrong password, the lock screen, and nobody sees the others' files.
v = VM('people', mem=1900)
time.sleep(6); v.key('ret')
P = 'sudo -n /usr/local/lib/ziggurat/people '
if v.wait_shell() and v.wait_desktop():
    v.ready()
    v.user('echo "gilgamesh-7" | ' + P + 'add gilgamesh; echo "inanna-9" | ' + P + 'password user; ' + P + 'login ask; id gilgamesh; echo secret > ~/Documents/mine.txt; ' + P + 'add "bad;name" </dev/null; echo answer $?')
    v.key('meta_l+l'); time.sleep(1.5); v.type('wrong\n'); time.sleep(3.5); v.shot('l1-lock'); v.type('inanna-9\n'); time.sleep(2); v.sh('pgrep -f "zigui lock" || echo unlocked')
    v.buf = ''; v.sh('systemctl reboot', timeout=1, quiet=True); v.again()
    if v.wait_shell():
        time.sleep(7); v.shot('l2-who'); v.key('down', 'ret'); time.sleep(0.5); v.type('nope\n'); time.sleep(4); v.shot('l3-wrong'); v.type('gilgamesh-7\n')
        time.sleep(4)
        if v.wait_desktop():
            time.sleep(5); v.shot('l4-gilgamesh'); v.sh('who; ps -o user= -C zigui | sort | uniq -c; runuser -u gilgamesh -- cat /home/user/Documents/mine.txt; ls -A /home/gilgamesh | head -12; runuser -u gilgamesh -- sudo -n true; echo "may change the system: $?"; systemctl --failed --no-legend')
            v.sh('tail -3 /home/gilgamesh/.local/share/ziggurat/desktop.log')
v.stop()
