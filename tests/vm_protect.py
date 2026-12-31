# Password protection: switch it on, type the password, wrong password, change it, power cut, switch it off again.
v = VM('protect', mem=2200)
def start(wait=6): time.sleep(wait); v.key('ret')
start()
if v.wait_shell() and v.wait_desktop():
    v.user('echo "a secret poem" > ~/Documents/poem.txt; mkdir -p ~/Music/a/b; head -c 60M /dev/urandom > ~/Music/a/b/big.bin; sha256sum ~/Music/a/b/big.bin | cut -c1-20 > ~/sum; touch ~/.config/ziggurat-setup-done')
    v.sh('touch /etc/changed-by-me; rm -f /etc/motd; mkdir -p /opt/x; setfattr -n user.note -v hi /opt/x; getcap /usr/bin/ping; sudo -u user sudo -n /usr/local/lib/ziggurat/protect on; ls /run/ziggurat/save; sync')
    v.sh('systemctl reboot', timeout=1, quiet=True); v.again(); time.sleep(7); v.shot('q1-new-password')
    for s in ('abc', 'uruk-2026', 'uruk-2027', 'uruk-2026', 'uruk-2026'): v.type(s + '\n'); time.sleep(0.5)
    time.sleep(2); v.shot('q2-locking')
    if v.wait_shell(90) and v.wait_desktop():
        v.sh('cat /home/user/Documents/poem.txt; [ "$(sha256sum /home/user/Music/a/b/big.bin | cut -c1-20)" = "$(cat /home/user/sum)" ] && echo "big file is the same"; ls -la /etc/changed-by-me; ls /etc/motd; getfattr -d /opt/x 2>/dev/null | tail -2; findmnt -no SOURCE /run/ziggurat/save; ls -la /run/ziggurat/outer; df -h /run/ziggurat/save /run/ziggurat/outer | cat; cat /home/user/.local/share/ziggurat/nothing 2>/dev/null; grep -c "secret poem" /run/ziggurat/outer/save.locked; systemctl --failed --no-legend')
        v.sh('printf "uruk-2026\\nur-nammu\\n" | sudo -u user sudo -n /usr/local/lib/ziggurat/protect password; echo changed $?; echo "more" >> /home/user/Documents/poem.txt; sync')
        v.buf = ''; v.qmp('system_reset'); v.again(); time.sleep(6); v.type('wrong\n'); time.sleep(4); v.shot('q3-wrong'); v.type('ur-nammu\n')
        if v.wait_shell(60) and v.wait_desktop():
            time.sleep(2); v.shot('q4-open'); v.sh('cat /home/user/Documents/poem.txt; sudo -u user sudo -n /usr/local/lib/ziggurat/protect off; systemctl reboot', timeout=3)
            v.again(); time.sleep(6); v.type('ur-nammu\n'); time.sleep(3); v.shot('q5-unlocking')
            if v.wait_shell(90) and v.wait_desktop():
                v.sh('cat /home/user/Documents/poem.txt; [ "$(sha256sum /home/user/Music/a/b/big.bin | cut -c1-20)" = "$(cat /home/user/sum)" ] && echo "big file is the same"; ls /run/ziggurat/save; ls /run/ziggurat/locked /etc/motd; findmnt -no SOURCE /run/ziggurat/save; systemctl --failed --no-legend')
v.stop()
