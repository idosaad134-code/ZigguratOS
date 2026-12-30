# A PC with two graphics chips.
v = VM('two', mem=1500, extra=['-device', 'virtio-gpu-pci'])
time.sleep(6); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    time.sleep(3); v.shot('t2-two-chips'); v.alive()
    v.user('grep -E "ready|starting|Providers|Provider |connected|lit" ~/.local/share/ziggurat/desktop.log'); v.sh('ls -d /sys/bus/pci/devices/*/drm; systemctl --failed --no-legend')
v.stop()
