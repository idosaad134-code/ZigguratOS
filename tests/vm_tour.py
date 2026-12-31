# Takes the pictures for the project page.   SHOT=desk, apps, more or start
part = os.environ.get('SHOT', 'desk')
v = VM('tour-' + part, mem=2300)
time.sleep(5)
if part == 'start':
    from PIL import Image
    while time.time() - v.t0 < 20:                      # until the yellow line of the menu is there
        if (255, 255, 85) in [c for n, c in Image.open(v.shot('p-boot-menu')).convert('RGB').crop((600, 300, 1300, 700)).getcolors(1 << 20) if n > 5000]: break
        time.sleep(0.4)
time.sleep(1); v.key('ret')
if part == 'start':
    for i in range(16): time.sleep(0.35); v.shot('p-start-%02d' % i)
if v.wait_shell() and v.wait_desktop():
    if part == 'start': time.sleep(5); v.shot('p-welcome')
    v.ready(); v.user('mkdir -p ~/Documents/programs; cp /usr/local/share/ziggurat/zs/examples/* ~/Documents/programs/; mkdir -p ~/Documents/School ~/Pictures/Holiday', quiet=True)
    v.plug('PHOTOS', [('/src/docs/images/gate.png', 'gate.png')]); v.user('cp ~/USB/PHOTOS/gate.png ~/Pictures/', quiet=True)
    if part == 'desk':
        v.user('zigui conf set theme babylon', quiet=True); time.sleep(2)
        v.user('zigui studio ~/Documents/programs/03-stars.zs & sleep 1.5', quiet=True); v.put('Ziggurat Studio  03-stars.zs', 216, 34, 900, 560); v.key('f5'); time.sleep(1.5); v.put('Stars', 40, 0); v.put('Stars', 420, 640, 640, 400)
        v.user('zigui watch & sleep 1', quiet=True); v.put('Watchtower', 1140, 560, 736, 440)
        v.user('zigui pigment ~/Pictures/gate.png & sleep 1.5', quiet=True); v.put('Pigment  gate.png', 1160, 34, 720, 500); time.sleep(14)
        v.user('zigui say "USB stick" "PHOTOS is on the desktop and in Scribe." usb', quiet=True)
        v.mouse(206, 650, button='right'); time.sleep(1); v.shot('p-desktop')
        v.key('esc'); v.user('pkill zs; pkill -f "zigui (studio|watch|pigment)"', quiet=True)
        for t in ('temple', 'babylon', 'clay', 'night', 'amber', 'phosphor'):
            v.user('zigui conf set theme %s; sleep 1.5; pgrep -f "^zigui nisaba" >/dev/null || { zigui nisaba ~/Notes.txt & zigui utu & sleep 1.6; }' % t, quiet=True)
            if t == 'temple': v.put('Nisaba  Notes.txt', 230, 60, 860, 480); v.put('Utu', 1180, 300)
            time.sleep(1); v.shot('p-theme-' + t)
    v.mouse(1700, 900, click=False)
    if part == 'apps':
        v.user('zigui scribe & sleep 1.5', quiet=True); v.photo('p-scribe', 'Scribe  Home'); v.key('ctrl+q'); time.sleep(0.5)
        v.user('zigui studio ~/Documents/programs/04-paddle.zs & sleep 1.5', quiet=True); v.put('Ziggurat Studio  04-paddle.zs', 40, 70, 1560, 900); time.sleep(0.6); x, y, w, h = v.spot('Ziggurat Studio  04-paddle.zs'); v.key('f5'); time.sleep(1.2); p = v.spot('Paddle'); v.put('Paddle', x + w - p[2] - 34, y + h - p[3] - 38); time.sleep(4); v.key('spc'); time.sleep(0.45); v.photo('p-studio', 'Ziggurat Studio  04-paddle.zs'); v.key('esc'); time.sleep(0.4); v.user('pkill zs', quiet=True); v.key('ctrl+q'); time.sleep(0.5)
        v.user('zigui pigment ~/Pictures/gate.png & sleep 1.6', quiet=True); v.photo('p-pigment', 'Pigment  gate.png'); v.key('ctrl+q'); time.sleep(0.5)
        v.user('zigui ur & sleep 1.5', quiet=True); x, y, w, h = v.spot('Ur Maker  Up the Temple'); v.mouse(x + 120, y + 20); v.mouse(1700, 900, click=False); time.sleep(0.6); v.photo('p-ur-maker', 'Ur Maker  Up the Temple'); v.key('alt+f4'); time.sleep(0.5)
        v.user('mkdir -p /tmp/m; sudo -n mkdir -p /srv/market', quiet=True)
        v.user('zigui control & sleep 1.5', quiet=True); v.key('right', 'down', 'down'); time.sleep(0.5); v.photo('p-control', 'Temple Control'); v.key('esc'); time.sleep(0.4)
        v.user('(for i in 1 2 3; do nice openssl speed -seconds 6 sha256 >/dev/null 2>&1; sleep 4; done) & zigui watch & sleep 45', timeout=60, quiet=True); v.photo('p-watchtower', 'Watchtower'); v.key('esc')
    if part == 'more':
        d = v.d + '/market.img'
        if os.path.exists(d): os.remove(d)
        v.plug('MARKET', [('/src/market/' + f, f) for f in os.listdir('/src/market') if f.endswith(('.zpk', '.txt'))])
        v.user('ZPM_SITE=file:///home/user/USB/MARKET zpm install twice; ZPM_SITE=file:///home/user/USB/MARKET zpm install royal-game-of-ur; ZPM_SITE=file:///home/user/USB/MARKET zigui market & sleep 3')
        v.photo('p-market', 'Tablet Market'); v.key('esc'); time.sleep(0.5)
        v.user('zs /usr/local/share/zpm/royal-game-of-ur/ur.zs & sleep 2', quiet=True); x, y, w, h = v.spot('Royal Game of Ur')
        for i in range(14): v.mouse(x + w * 0.88, y + h * 0.42); time.sleep(1); [v.mouse(x + w * k, y + h * 0.745) for k in (0.08, 0.12, 0.16)]; time.sleep(1.5)
        v.mouse(1700, 900, click=False); time.sleep(0.4)
        v.photo('p-ur-game', 'Royal Game of Ur'); v.key('esc'); time.sleep(0.4)
        v.user('echo inanna-9 | sudo -n /usr/local/lib/ziggurat/people password user; echo gil | sudo -n /usr/local/lib/ziggurat/people add gilgamesh; sudo -n /usr/local/lib/ziggurat/people login ask', quiet=True)
        v.buf = ''; v.sh('systemctl reboot', timeout=1, quiet=True); v.again(); v.wait_shell(); time.sleep(7); v.shot('p-login')
v.stop()
