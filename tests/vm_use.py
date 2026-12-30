# Everyday use on the finished system: a second keyboard language, opening files with Enter, a video file, updates, and how busy it is when idle.
v = VM('use', mem=2300)
time.sleep(6); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    time.sleep(2)
    v.sh('grep -m1 PRETTY /etc/os-release; cat /home/user/.local/share/ziggurat/desktop.log | head -2; top -b -n 2 -d 4 | awk "/^top/{n++} n==2" | sed -n "1,12p"', timeout=30)
    v.user('setxkbmap -layout us,ru -option grp:alt_shift_toggle'); v.key('alt+shift'); time.sleep(0.6); v.type('abc'); time.sleep(0.4); v.shot('z1-second-language'); v.key('ctrl+u'); v.key('alt+shift'); time.sleep(0.3)
    v.key('meta_l'); time.sleep(0.7); v.key('f2'); time.sleep(1.6)                     # Files: go to Notes.txt and press Enter
    v.key('end', 'ret'); time.sleep(2.2); v.shot('z2-notes'); v.key('ctrl+q'); time.sleep(0.4); v.key('f10'); time.sleep(0.4)
    v.key('meta_l+left'); time.sleep(0.6); v.key('meta_l'); time.sleep(0.6); v.key('f5'); time.sleep(1)
    for k in ('9', 'shift+8', '7', 'ret'): v.key(k)
    time.sleep(0.4); v.shot('z3-calc-tiled'); v.key('alt+f4'); time.sleep(0.4)
    img = v.d + '/clip.img'
    if os.path.exists(img): os.remove(img)
    run('ffmpeg', '-y', '-loglevel', 'error', '-f', 'lavfi', '-i', 'testsrc2=size=1280x720:rate=30:duration=20', '-f', 'lavfi', '-i', 'sine=440:duration=20', '-c:v', 'libx264', '-preset', 'ultrafast', '-pix_fmt', 'yuv420p', '-c:a', 'aac', '/tmp/clip.mp4')
    run('mkfs.vfat', '-n', 'CLIPS', '-C', img, '65536'); run('mcopy', '-i', img, '/tmp/clip.mp4', '::/clip.mp4')
    v.qmp('blockdev-add', driver='raw', **{'node-name': 'cl', 'file': {'driver': 'file', 'filename': img}})
    v.qmp('device_add', driver='usb-storage', id='cl1', bus='xhci.0', drive='cl', removable=True); time.sleep(2.5)
    v.user('open-file ~/USB/CLIPS/clip.mp4 >/tmp/mpv.log 2>&1 & sleep 4; grep -aoE "VO: .*|AO: .*" /tmp/mpv.log'); v.shot('z4-video'); v.key('q')
    v.user('report; wc -l < ~/Report.txt; grep -c "^==" ~/Report.txt; grep -iE "([0-9a-f]{2}:){5}" ~/Report.txt | head -3; sed -n "/== screens/,/== desktop/p" ~/Report.txt | head -12')
    v.sh('timeout 60 apt-get update 2>&1 | tail -2; apt-get -s upgrade 2>&1 | grep -E "^Inst|upgraded" | head -8', timeout=70)
    v.sh('systemctl --failed --no-legend; journalctl -b -p err --no-pager | tail -8 | cut -c1-180')
v.stop()
