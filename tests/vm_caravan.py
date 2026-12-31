# Two PCs on one cable: they find each other, one sends a file, the other says yes.
a = VM('caravan-a', mem=1300, lan=(17770, 1), windows=False)
b = VM('caravan-b', mem=1300, lan=(17770, 2), windows=False)
time.sleep(7); a.key('ret'); b.key('ret')
import threading
up = {}
def start(v): up[v.name] = v.wait_shell() and v.wait_desktop()
both = [threading.Thread(target=start, args=(v,)) for v in (a, b)]
for t in both: t.start()
for t in both: t.join()
if all(up.values()):
    for v, n in ((a, 1), (b, 2)):
        v.ready()
        v.sh('d=$(ls /sys/class/net | while read x; do grep -q ":77:" /sys/class/net/$x/address && echo $x; done); nmcli dev set $d managed no; ip addr add 10.55.0.%d/24 broadcast + dev $d; ip link set $d up; hostname %s' % (n, ('uruk', 'eridu')[n - 1]))
    a.user('head -c 30M /dev/urandom > ~/Documents/tablet.bin; sha256sum ~/Documents/tablet.bin | cut -c1-16')
    b.sh('nft list ruleset | grep -c 5770')
    a.sh('ping -c 2 -W 1 10.55.0.2 | tail -2')
    b.app('caravan', 1.5); a.user('zigui caravan ~/Documents/tablet.bin & sleep 5'); a.shot('k1-found')
    b.sh('nft list ruleset | grep -c 5770')
    a.mouse(1130, 745, click=False); a.sh('xwininfo() { runuser -u user -- env DISPLAY=:0 XAUTHORITY=$(ls -t /tmp/serverauth.* /home/user/.serverauth.* 2>/dev/null | head -1) xwininfo "$@"; }; xwininfo -name Caravan | grep Absolute', quiet=True)
    import re as _re
    g = a.user('xwininfo -name Caravan | sed -n "s/.*Absolute upper-left [XY]: *//p" | tr "\n" " "').split()
    x, y = int(g[0]), int(g[1])
    a.mouse(x + 60 * 2, y + 102 * 2); time.sleep(2.5); b.shot('k2-question'); b.key('ret'); time.sleep(4); a.shot('k3-sent'); b.shot('k4-got')
    b.user('ls -la ~/Downloads; sha256sum ~/Downloads/tablet.bin | cut -c1-16')
a.stop(); b.stop()
