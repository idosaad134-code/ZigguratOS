# A stick made by copying files (what Rufus calls "ISO mode"): one FAT partition, no empty space behind it.
d = '/work/vm/fat'; os.makedirs(d, exist_ok=True)
stick, part = d + '/fat.img', d + '/part.img'
for f in (stick, part):
    if os.path.exists(f): os.remove(f)
MB = 2600
run('mkfs.vfat', '-F', '32', '-n', 'ZIGGURATOS', '-C', part, str(MB * 1024))
run('sh', '-c', 'cd /work/iso && mcopy -s -Q -i %s .disk EFI boot ziggurat ::/' % part)
run('truncate', '-s', '%dM' % (MB + 2), stick)
subprocess.run(['sfdisk', '-q', stick], input='label: dos\nstart=2048,size=%dM,type=c,bootable\n' % MB, text=True, check=True)
run('dd', 'if=' + part, 'of=' + stick, 'bs=1M', 'seek=1', 'conv=notrunc,sparse'); os.remove(part)
v = VM('fat', media=stick)
time.sleep(5); v.key('ret'); time.sleep(6); v.shot('d1-making-room')
if v.wait_shell(80) and v.wait_desktop():
    time.sleep(2); v.shot('d2-desktop')
    v.sh('cat /run/ziggurat/disk /run/ziggurat/nosave; findmnt -no SOURCE,FSTYPE,SIZE /run/ziggurat/save; ls -la /run/ziggurat/medium/ziggurat; systemctl --failed --no-legend')
    v.user('echo kept > ~/Documents/fat-test.txt; sync')
    v.sh('systemctl reboot', timeout=1, quiet=True); time.sleep(12); v.key('ret')
    if v.wait_shell(80):
        v.sh('cat /home/user/Documents/fat-test.txt; cat /run/ziggurat/nosave')
v.stop()
