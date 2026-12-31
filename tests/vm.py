"""A virtual PC to start ZigguratOS in, driven like a person would: look at the screen, press keys, use the mouse.

    vm.py <steps.py>      steps get a ready VM class; see tests/vm_*.py
Runs inside the tools folder. A root shell on the serial port is slipped in from outside (systemd credentials),
so the system file being tested is exactly the one that goes on the stick.
"""
import base64
import json
import os
import re
import socket
import subprocess
import sys
import time

ISO = os.environ.get('ISO', '/work/ziggurat.iso')
SHOTS = '/src/shots'
SHELL = b'''[Unit]
Description=Test shell
DefaultDependencies=no
After=sysinit.target
[Service]
ExecStartPre=/bin/echo ZIGSHELL
ExecStart=/bin/bash --norc --noprofile
StandardInput=tty
StandardOutput=tty
StandardError=tty
TTYPath=/dev/ttyS0
Restart=always
Environment=HOME=/root TERM=dumb PS1=
'''


def run(*a, **k):
    return subprocess.run(a, check=True, capture_output=True, text=True, **k).stdout


class VM:
    def __init__(self, name, firmware='secureboot', media='usb', stick_gb=8, extra=(), mem=1800, keep=False, windows=True, res=(1920, 1080), sound='usb', net=True, gpu='VGA,vgamem_mb=64', nic='e1000e', cpu='host', usb='qemu-xhci', lan=None):
        self.name, self.d, self.bios = name, '/work/vm/' + name, firmware == 'bios'
        os.makedirs(self.d, exist_ok=True)
        os.makedirs(SHOTS, exist_ok=True)
        self.t0 = time.time()
        d = self.d
        args = ['qemu-system-x86_64', '-enable-kvm', '-cpu', cpu, '-smp', '4', '-m', str(mem), '-display', 'none',
                '-machine', 'q35' + (',smm=on' if firmware == 'secureboot' else ''), '-rtc', 'base=localtime',
                '-device', usb + ',id=xhci', '-device', 'usb-kbd,bus=xhci.0', '-device', 'usb-tablet,bus=xhci.0',
                '-device', gpu + (',edid=on,xres=%d,yres=%d' % res if gpu.startswith(('VGA', 'virtio', 'bochs', 'qxl')) else ''),
                '-qmp', 'unix:%s/qmp,server=on,wait=off' % d, '-serial', 'unix:%s/serial,server=on,wait=off' % d,
                '-no-reboot' if False else '-boot', 'menu=off']
        if firmware in ('secureboot', 'uefi'):
            code, var = ('OVMF_CODE_4M.secboot.fd', 'OVMF_VARS_4M.ms.fd') if firmware == 'secureboot' else ('OVMF_CODE_4M.fd', 'OVMF_VARS_4M.fd')
            if not (keep and os.path.exists(d + '/vars.fd')):
                run('cp', '/usr/share/OVMF/' + var, d + '/vars.fd')
            args += ['-drive', 'if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/' + code, '-drive', 'if=pflash,format=raw,file=%s/vars.fd' % d]
            if firmware == 'secureboot':
                args += ['-global', 'driver=cfi.pflash01,property=secure,value=on']
        if media == 'usb':
            if not (keep and os.path.exists(d + '/stick.img')):
                run('cp', '--sparse=always', ISO, d + '/stick.img')
                run('truncate', '-s', '%dG' % stick_gb, d + '/stick.img')
            args += ['-drive', 'if=none,id=stick,format=raw,cache=unsafe,file=%s/stick.img' % d, '-device', 'usb-storage,bus=xhci.0,drive=stick,removable=on,bootindex=1']
        elif media == 'cd':
            args += ['-drive', 'if=none,id=cd,media=cdrom,readonly=on,file=' + ISO, '-device', 'ide-cd,drive=cd,bootindex=1']
        elif media:
            args += ['-drive', 'if=none,id=stick,format=raw,cache=unsafe,file=' + media, '-device', 'usb-storage,bus=xhci.0,drive=stick,removable=on,bootindex=1']
        if windows:
            self.win = d + '/windows.img'
            if not (keep and os.path.exists(self.win)):
                make_windows_disk(self.win)
            self.win_sum = run('sha256sum', self.win).split()[0]
            args += ['-drive', 'if=none,id=win,format=raw,file=' + self.win, '-device', 'nvme,drive=win,serial=WINDOWS,bootindex=9']
        if net:
            args += ['-netdev', 'user,id=n0', '-device', nic + ',netdev=n0']
        else:
            args += ['-nic', 'none']
        if lan:                                 # a second card, on a cable between two virtual PCs
            args += ['-netdev', 'socket,id=n1,%s=127.0.0.1:%d' % ('listen' if lan[1] == 1 else 'connect', lan[0]), '-device', 'virtio-net-pci,netdev=n1,mac=52:54:00:00:77:%02x' % lan[1]]
        self.wav = d + '/sound.wav'
        args += ['-audiodev', 'wav,id=snd,path=%s,out.frequency=48000' % self.wav]
        args += ['-device', 'usb-audio,bus=xhci.0,audiodev=snd'] if sound == 'usb' else ['-device', 'intel-hda', '-device', 'hda-duplex,audiodev=snd'] if sound == 'hda' else ['-device', sound + ',audiodev=snd']
        for key, body in (('systemd.extra-unit.zigtest.service', SHELL), ('systemd.unit-dropin.multi-user.target', b'[Unit]\nWants=zigtest.service\n')):
            args += ['-smbios', 'type=11,value=io.systemd.credential.binary:%s=%s' % (key, base64.b64encode(body).decode())]
        args += list(extra)
        self.log = open(d + '/qemu.log', 'w')
        self.p = subprocess.Popen(args, stdout=self.log, stderr=self.log)
        self.q = self._connect(d + '/qmp')
        self.qf = self.q.makefile('rw')
        self.qf.readline()
        self.qmp('qmp_capabilities')
        self.s = self._connect(d + '/serial')
        self.s.settimeout(0.5)
        self.buf = ''

    def _connect(self, path):
        for _ in range(100):
            try:
                s = socket.socket(socket.AF_UNIX)
                s.connect(path)
                return s
            except OSError:
                if self.p.poll() is not None:
                    raise SystemExit('the virtual PC did not start: ' + open(self.d + '/qemu.log').read())
                time.sleep(0.05)
        raise SystemExit('no connection to ' + path)

    def say(self, *a):
        print('[%s %5.1fs]' % (self.name, time.time() - self.t0), *a, flush=True)

    def qmp(self, cmd, **kw):
        self.qf.write(json.dumps({'execute': cmd, 'arguments': kw} if kw else {'execute': cmd}) + '\n')
        self.qf.flush()
        while True:
            line = self.qf.readline()
            if not line:
                return None
            r = json.loads(line)
            if 'return' in r or 'error' in r:
                if 'error' in r:
                    self.say('qmp error', r['error'])
                return r.get('return')

    def shot(self, name):
        path = '%s/%s.png' % (SHOTS, name)
        self.qmp('screendump', filename=path, format='png')
        self.say('picture', name)
        return path

    KEYS = {' ': 'spc', '\n': 'ret', '-': 'minus', '=': 'equal', '.': 'dot', ',': 'comma', '/': 'slash', ';': 'semicolon', "'": 'apostrophe', '\\': 'backslash'}
    SHIFT = {'_': 'minus', '+': 'equal', ':': 'semicolon', '?': 'slash', '!': '1', '@': '2', '#': '3', '$': '4', '%': '5', '^': '6', '&': '7', '*': '8', '(': '9', ')': '0', '"': 'apostrophe', '|': 'backslash', '~': 'grave_accent', '>': 'dot', '<': 'comma'}

    def key(self, *names, wait=0.15):
        for n in names:
            self.qmp('send-key', keys=[{'type': 'qcode', 'data': k} for k in n.split('+')], **{'hold-time': 60})
            time.sleep(wait)

    def type(self, s):
        for ch in s:
            if ch in self.SHIFT:
                self.key('shift+' + self.SHIFT[ch], wait=0.05)
            elif ch.isupper():
                self.key('shift+' + ch.lower(), wait=0.05)
            else:
                self.key(self.KEYS.get(ch, ch), wait=0.05)

    def mouse(self, x, y, click=True, button='left', size=(1920, 1080)):
        ev = [{'type': 'abs', 'data': {'axis': a, 'value': int(v * 32767 / m)}} for a, v, m in (('x', x, size[0]), ('y', y, size[1]))]
        self.qmp('input-send-event', events=ev)
        time.sleep(0.15)
        if click:
            for down in (True, False):
                self.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': down, 'button': button}}])
                time.sleep(0.08)

    def _read(self):
        try:
            data = self.s.recv(65536)
            self.buf += data.decode('utf-8', 'replace').replace('\r', '')
            return bool(data)
        except (TimeoutError, socket.timeout):
            return False

    def sh(self, cmd, timeout=20, quiet=False):
        """Runs a command as root inside the virtual PC and returns what it printed."""
        self.n = getattr(self, 'n', 0) + 1
        tag = 'Q%d' % self.n
        self.buf = ''
        self.s.sendall(('echo %s""BEGIN; { %s\n} 2>&1 </dev/null; echo %s""END $?\n' % (tag, cmd, tag)).encode())
        end = time.time() + timeout
        while time.time() < end:
            self._read()
            m = re.search(tag + r'BEGIN\n(.*?)' + tag + r'END (\d+)', self.buf, re.S)
            if m:
                self.code = int(m.group(2))
                out = m.group(1).strip()
                if not quiet:
                    self.say('$', cmd.strip().split('\n')[0][:110])
                    if out:
                        print('    ' + out.replace('\n', '\n    '), flush=True)
                return out
        self.code = None
        self.say('no answer to:', cmd[:80], '| last output:', repr(self.buf[-200:]))
        return ''

    def user(self, cmd, **k):
        q = cmd.replace("'", "'\\''")
        return self.sh("runuser -u user -- env HOME=/home/user XDG_RUNTIME_DIR=/run/user/1000 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus DISPLAY=:0 "
                       "XAUTHORITY=$(ls -t /home/user/.Xauthority /tmp/serverauth.* 2>/dev/null | head -1) $(tr '\\0' '\\n' < /proc/$(pgrep -o xfwm4)/environ 2>/dev/null | grep -E '^(ZIG|XCURSOR|MOZ|XDG_CUR)' | tr '\\n' ' ') "
                       "bash -c 'cd; " + q + "'", **k)

    def wait_shell(self, timeout=70):
        """Only listens until the system says hello: typing earlier would end up in the boot menu."""
        end = time.time() + timeout
        self.buf = ''
        while time.time() < end:
            if self.p.poll() is not None:
                self.say('the virtual PC switched off')
                return False
            self._read()
            if 'ZIGSHELL' in self.buf:
                while 'READY' not in self.buf and time.time() < end:    # letters sent before it really listens get lost
                    self.s.sendall(b'\x03\necho REA""DY\n')
                    wait = time.time() + 0.5
                    while 'READY' not in self.buf and time.time() < wait:
                        self._read()
                self.say('system is up')
                return True
        self.say('NO SHELL after %ds' % timeout, '| last output:', repr(self.buf[-200:]))
        self.shot(self.name + '-stuck')
        self.type('systemctl --no-pager list-jobs; systemctl --no-pager status zigtest | head -9; sudo ls /run/credentials/@system\n')   # if there is a desktop, its terminal can tell more
        time.sleep(1.5)
        self.shot(self.name + '-stuck2')
        return False

    def again(self, timeout=45, keys=()):
        """After a restart: waits until the PC starts from the stick, then picks a line in the first menu."""
        end = time.time() + timeout
        if self.bios:                           # an old BIOS says nothing on the serial line
            time.sleep(11)
        while not self.bios and time.time() < end and not re.search(r'starting Boot|Booting from', self.buf):
            self._read()
        time.sleep(0 if self.bios else 4.5)
        self.key(*keys, 'ret')

    def wait_desktop(self, timeout=40):
        end = time.time() + timeout
        while time.time() < end:
            if self.sh('pgrep -x xfwm4 >/dev/null && pgrep -x zigui >/dev/null && echo yes', quiet=True) == 'yes':
                self.say('desktop is up')
                return True
            time.sleep(0.5)
        self.say('NO DESKTOP')
        self.sh('tail -40 /home/user/.local/share/ziggurat/desktop.log')
        return False

    def ready(self):
        """Closes the welcome tour, so that a test begins on an empty desktop."""
        self.sh('for i in $(seq 30); do pgrep -f "zigui welcome" >/dev/null && break; sleep 0.2; done; sleep 0.8; runuser -u user -- touch /home/user/.config/ziggurat-setup-done; pkill -f "zigui welcome"', quiet=True)
        time.sleep(0.6)

    def app(self, name, wait=2):
        """Opens something the way people do: the Win key, a few letters, Enter."""
        self.key('meta_l')
        time.sleep(0.8)
        self.type(name)
        time.sleep(0.6)
        self.key('ret')
        time.sleep(wait)

    def plug(self, label, files=(), mb=64):
        """Plugs in a USB stick with some files on it."""
        img = '%s/%s.img' % (self.d, label.lower())
        if os.path.exists(img):
            os.remove(img)
        run('mkfs.vfat', '-n', label, '-C', img, str(mb * 1024))
        for f, to in files:
            run('mcopy', '-i', img, f, '::/' + to)
        self.qmp('blockdev-add', driver='raw', **{'node-name': 'n' + label.lower(), 'file': {'driver': 'file', 'filename': img}})
        self.qmp('device_add', driver='usb-storage', id='d' + label.lower(), bus='xhci.0', drive='n' + label.lower(), removable=True)
        time.sleep(3)
        return img

    def spot(self, title):
        """Where a window is: x, y, width, height of its inside."""
        o = self.user('xwininfo -name "%s" | sed -nE "s/.*(Absolute upper-left [XY]|Width|Height): *//p" | tr "\\n" " "' % title, quiet=True).split()
        return [int(n) for n in o[:4]]

    def put(self, title, x, y, w=None, h=None):
        a = self.spot(title)
        self.user("zs -e 'PLACE(\"%s\", %d, %d, %d, %d);'" % (title, x, y, w or a[2], h or a[3]), quiet=True)

    def photo(self, name, title, margin=14):
        """A picture of one window with a bit of desktop around it."""
        from PIL import Image
        x, y, w, h = self.spot(title)
        im = Image.open(self.shot(name)).convert('RGB')
        im.crop((max(0, x - 16 - margin), max(0, y - 20 - margin), min(im.width, x + w + 26 + margin), min(im.height, y + h + 26 + margin))).save('%s/%s.png' % (SHOTS, name))

    def alive(self):
        a = open(self.shot(self.name + '-alive'), 'rb').read()
        time.sleep(2.2)
        b = open(self.shot(self.name + '-alive'), 'rb').read()
        self.say('screen keeps moving: good' if a != b else 'SCREEN IS FROZEN')
        return a != b

    def wait_off(self, timeout=40):
        try:
            self.p.wait(timeout)
            self.say('switched off by itself')
            return True
        except subprocess.TimeoutExpired:
            self.say('DID NOT SWITCH OFF')
            return False

    def stop(self):
        if self.p.poll() is None:
            self.p.kill()
            self.p.wait()
        if hasattr(self, 'win_sum'):
            same = run('sha256sum', self.win).split()[0] == self.win_sum
            self.say('Windows disk untouched, every byte the same' if same else 'WINDOWS DISK CHANGED !!!')


def make_windows_disk(path):
    """A stand-in for the PC's own disk: a start-up partition, a data partition, a Linux swap partition to tempt careless systems."""
    run('rm', '-f', path)
    run('truncate', '-s', '1200M', path)
    subprocess.run(['sfdisk', '-q', path], input='label: gpt\nsize=200M,type=uefi,name="EFI system partition"\nsize=700M,type=EBD0A0A2-B9E5-4433-87C0-68B6B72699C7,name="Basic data partition"\nsize=200M,type=swap\n', text=True, check=True)
    small = path + '.part'
    run('rm', '-f', small)
    run('mkfs.vfat', '-n', 'SYSTEM', '-C', small, str(200 * 1024))
    subprocess.run(['mcopy', '-i', small, '-', '::/bootmgfw.txt'], input=b'pretend Windows start-up file', check=True)
    run('dd', 'if=' + small, 'of=' + path, 'bs=1M', 'seek=1', 'conv=notrunc')
    run('rm', '-f', small)
    run('mkfs.vfat', '-n', 'WINDATA', '-C', small, str(700 * 1024))
    run('dd', 'if=' + small, 'of=' + path, 'bs=1M', 'seek=201', 'conv=notrunc')
    run('rm', '-f', small)
    run('truncate', '-s', '200M', small)
    run('mkswap', small)
    run('dd', 'if=' + small, 'of=' + path, 'bs=1M', 'seek=901', 'conv=notrunc')
    run('rm', '-f', small)


if __name__ == '__main__':
    exec(compile(open(sys.argv[1]).read(), sys.argv[1], 'exec'))
