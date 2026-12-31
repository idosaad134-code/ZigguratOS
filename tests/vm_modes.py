# The two special start modes: "Test this PC" and "Recovery".
which = os.environ.get('MODE', 'test')
v = VM('mode-' + which)
time.sleep(6); v.key(*(['down'] * (3 if which == 'test' else 4)), 'ret')
if v.wait_shell():
    time.sleep(6); v.shot('m-%s-1' % which)
    if which == 'test': v.sh('cat /home/user/Hardware.txt | head -12'); v.key('ret')
    else: v.key('2'); time.sleep(0.8); v.key('y'); time.sleep(2); v.shot('m-recovery-2'); v.key('spc'); time.sleep(0.5); v.key('4'); time.sleep(0.6); v.shot('m-recovery-3'); v.key('n'); time.sleep(0.3); v.key('1')
    if v.wait_desktop(): time.sleep(2.5); v.shot('m-%s-desktop' % which)
    v.sh('ls -d /home/user/Old* 2>/dev/null; systemctl --failed --no-legend')
v.stop()
