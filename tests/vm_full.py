# A stick with no room left behind the system: it must still start and say clearly that nothing is kept. Also: is NVIDIA's driver accepted under Secure Boot?
d = '/work/vm/full'; os.makedirs(d, exist_ok=True)
run('cp', '--sparse=always', ISO, d + '/exact.img'); run('truncate', '-s', '+64M', d + '/exact.img')
v = VM('full', media=d + '/exact.img', mem=1500)
time.sleep(6); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    time.sleep(3); v.shot('h1-nosave'); v.sh('cat /run/ziggurat/nosave; modprobe nvidia; dmesg | grep -iE "nvidia|NVRM|key was rejected|lockdown" | tail -6; cat /home/user/.local/share/ziggurat/desktop.log | head -5')
v.stop()
