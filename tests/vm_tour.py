# Takes the pictures for the project page from the running system.   ONLY=desktop takes just the main one.
import re as _re
from PIL import Image
OUT = '/src/docs/images/'
v = VM('tour', mem=2700, extra=['-audiodev', 'none,id=snd2', '-device', 'intel-hda', '-device', 'hda-duplex,audiodev=snd2'])


def save(name, *titles, margin=56, box=None):
    """The whole screen, or just the named windows with some background around them."""
    im = Image.open(v.shot('tour')).convert('RGB')
    if box:
        im = im.crop(box)
    if titles:
        boxes = []
        for t in titles:
            o = v.user("xwininfo -name '%s'" % t, quiet=True)
            n = [int(_re.search(k + r':\s*(-?\d+)', o).group(1)) for k in ('Absolute upper-left X', 'Absolute upper-left Y', 'Width', 'Height')]
            boxes.append((n[0] - 16, n[1] - 20, n[0] + n[2] + 26, n[1] + n[3] + 26))
        x0, y0 = min(b[0] for b in boxes) - margin, min(b[1] for b in boxes) - margin
        x1, y1 = max(b[2] for b in boxes) + margin, max(b[3] for b in boxes) + margin
        im = im.crop((max(0, x0), max(0, y0), min(1920, x1), min(1080, y1)))
    if len(im.getcolors(1 << 24)) <= 256:            # the desktop alone has few colours; websites and videos keep all of theirs
        im = im.quantize(256, dither=Image.Dither.NONE)
    im.save(OUT + name + '.png', optimize=True)
    v.say('saved', name, im.size)


def slow(t):
    for ch in t:
        v.type(ch)
        time.sleep(0.09)


for _ in range(60):                      # the boot menu, as soon as it is there
    im = Image.open(v.shot('tour')).convert('RGB')
    if im.size == (1920, 1080) and im.getpixel((740, 402)) == (255, 255, 85):
        break
    time.sleep(0.3)
save('boot-menu'); v.key('ret'); time.sleep(3.2); save('first-start', box=(0, 0, 1280, 720))
CODE = """#include <stdio.h>

/* Counts the steps of the temple. */
int main(void)
{
    int steps = 0;

    for (int tier = 1; tier <= 6; tier++)
        steps += tier * 8;

    printf("%d steps to the top.\\n", steps);
    return 0;
}
"""
if v.wait_shell() and v.wait_desktop():
    time.sleep(3.5)
    v.sh('timedatectl set-timezone Europe/London; cd /home/user; touch .config/ziggurat-setup-done; echo %s | base64 -d > Documents/temple.c; '
         'printf "bread\\nmilk\\nfloppy disks\\n" > Documents/shopping.txt; cp /usr/local/share/ziggurat/test.wav Music/evening.wav; chown -R user:user .; pkill xterm'
         % base64.b64encode(CODE.encode()).decode(), quiet=True)
    time.sleep(1); v.mouse(1880, 1000, click=False)
    v.sh('apt-get update >/dev/null 2>&1; apt-get install -y --no-install-recommends wmctrl 2>&1 | tail -1', timeout=60)     # only here, to arrange the last picture
    if os.environ.get('ONLY') != 'desktop':
        v.user('ZIG_WINDOW=1 files ~ ~/Documents >/dev/null 2>&1 & sleep 2', quiet=True); v.key('down', 'down'); time.sleep(0.5); save('files', 'Files'); v.key('f10'); time.sleep(0.8)
        v.user('ZIG_WINDOW=1 edit ~/Documents/temple.c >/dev/null 2>&1 & sleep 2', quiet=True); v.key('down', 'down', 'down'); time.sleep(0.5); save('editor', 'Text editor'); v.key('ctrl+q'); time.sleep(0.8)
        v.user('zigui sound & sleep 2.5', quiet=True); save('sound', 'Sound'); v.key('esc'); time.sleep(0.6)
        v.user('zigui calc & sleep 1.2', quiet=True); slow('200+10%\n'); time.sleep(0.3); slow('1920*1080\n'); time.sleep(0.4)
        v.user('zigui snake & sleep 1.2', quiet=True); v.key('right'); time.sleep(0.8); v.key('down'); time.sleep(0.5); v.key('right'); time.sleep(0.4); v.key('up'); time.sleep(0.3); save('games', 'Calculator', 'Snake  Score 0')
        v.sh('pkill -f "zigui snake"; pkill -f "zigui calc"', quiet=True); time.sleep(0.6)
        v.user('web "https://en.wikipedia.org/wiki/Ziggurat" & sleep 9', quiet=True); v.key('meta_l+up'); time.sleep(2); save('web'); v.sh('pkill firefox', quiet=True)
        for _ in range(20):
            time.sleep(0.5)
            if v.sh('pgrep firefox >/dev/null || echo gone', quiet=True) == 'gone': break
    v.user('terminal & sleep 2', quiet=True); slow('dir\n'); time.sleep(0.6); slow('calc 1920*1080\n'); time.sleep(0.6)
    v.user('web "https://www.youtube.com/watch?v=aqz-KE-bpKQ&persist_gl=1&gl=US&persist_hl=1&hl=en" & sleep 0.2', quiet=True); time.sleep(13); v.key('k'); time.sleep(1.5); v.key('t'); time.sleep(15)
    v.user('zigui snake & sleep 1; wmctrl -r "Snake  Score 0" -e 0,1424,650,-1,-1', quiet=True); v.mouse(1330, 560, click=False); time.sleep(0.3)
    v.key('right'); time.sleep(0.5); v.key('up'); time.sleep(0.35); v.key('right'); v.key('meta_l'); time.sleep(0.75); save('desktop')
v.stop()
