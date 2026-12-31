# Different hardware: every line is another PC. Start it, look at the desktop, and ask the system what it found.
SETS = {
    'old-bios':   dict(firmware='bios', gpu='VGA,vgamem_mb=16', nic='rtl8139', sound='AC97', cpu='Nehalem', mem=1200, res=(1024, 768)),
    'uefi-virtio': dict(firmware='uefi', gpu='virtio-vga', nic='virtio-net-pci', sound='hda', cpu='host', mem=1500, res=(1366, 768)),
    'server-parts': dict(firmware='uefi', gpu='virtio-vga', nic='vmxnet3', sound='ES1370', cpu='Skylake-Client', mem=1500, res=(1920, 1200)),
    'big-4k':     dict(firmware='uefi', gpu='VGA,vgamem_mb=128', nic='e1000', sound='usb', cpu='EPYC', mem=2200, res=(3840, 2160)),
    'small':      dict(firmware='secureboot', gpu='bochs-display', nic='igb', sound='hda', cpu='host', mem=1000, res=(1280, 800)),
    'no-net':     dict(firmware='secureboot', gpu='VGA,vgamem_mb=64', net=False, sound='hda', cpu='host', mem=1200, res=(1600, 900)),
}
n = os.environ.get('PC', 'old-bios')
v = VM('pc-' + n, **SETS[n])
time.sleep(6.5); v.key('ret')
good = v.wait_shell(100) and v.wait_desktop(60)
if good:
    v.ready(); v.shot('x-' + n); v.alive()
    v.sh('/usr/local/lib/ziggurat/hardware | grep -E "^(cpu|memory|graphics|sound|cable|start)"; systemctl --failed --no-legend; free -m | sed -n 2p; cat /var/log/ziggurat-crashes')
    v.user('xdpyinfo | grep dimensions; pactl list short sinks | cut -f2; for i in 1 2 3 4 5 6; do nmcli -t -f STATE general | grep -q "^connected" && break; sleep 1; done; nmcli -t -f STATE general; zigui conf get theme; xprop -root _ZIGGURAT_SCALE')
print('RESULT %-12s %s' % (n, 'works' if good else 'DOES NOT WORK'))
v.stop()
