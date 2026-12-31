# A laptop battery, pretended by a test module of the kernel: charging, in use, and almost empty.
v = VM('battery', mem=1300)
time.sleep(6); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    v.ready()
    v.sh('modprobe test_power; cd /sys/module/test_power/parameters; echo discharging > battery_status; echo 62 > battery_capacity; ls /sys/class/power_supply; /usr/local/lib/ziggurat/hardware | grep "^battery"')
    time.sleep(4); v.shot('n6-battery')
    v.sh('echo 9 > /sys/module/test_power/parameters/battery_capacity'); time.sleep(5); v.shot('n7-battery-low'); v.user('tail -1 ~/.local/share/ziggurat/messages')
    v.sh('echo charging > /sys/module/test_power/parameters/battery_status'); time.sleep(4.5); v.shot('n8-battery-charging')
v.stop()
