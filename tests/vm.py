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
    def __init__(self, name, firmware='secureboot', media='usb', stick_gb=8, extra=(), mem=1800, keep=False, windows=True, res=(1920, 1080), sound='usb', net=True):
        self.name, self.d = name, '/work/vm/' + name
        os.makedirs(self.d, exist_ok=True)
        os.makedirs(SHOTS, exist_ok=True)
        self.t0 = time.time()
        d = self.d
        args = ['qemu-system-x86_64', '-enable-kvm', '-cpu', 'host', '-smp', '4', '-m', str(mem), '-display', 'none',
                '-machine', 'q35' + (',smm=on' if firmware == 'secureboot' else ''), '-rtc', 'base=localtime',
                '-device', 'qemu-xhci,id=xhci', '-device', 'usb-kbd,bus=xhci.0', '-device', 'usb-tablet,bus=xhci.0',
                '-device', 'VGA,vgamem_mb=64,edid=on,xres=%d,yres=%d' % res,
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
            args += ['-netdev', 'user,id=n0', '-device', 'e1000e,netdev=n0']
        self.wav = d + '/sound.wav'
        args += ['-audiodev', 'wav,id=snd,path=%s,out.frequency=48000' % self.wav]
        args += ['-device', 'usb-audio,bus=xhci.0,audiodev=snd'] if sound == 'usb' else ['-device', 'intel-hda', '-device', 'hda-duplex,audiodev=snd']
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
                time.sleep(0.3)
                self.say('system is up')
                return True
        self.say('NO SHELL after %ds' % timeout)
        self.shot(self.name + '-stuck')
        return False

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
