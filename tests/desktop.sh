#!/bin/bash
# Starts the real desktop on a virtual screen and runs a list of steps: tests/desktop.sh <steps file> [WxH]
# Runs inside the tools folder. Nothing it does is kept in the system.
STEPS=$1; SIZE=${2:-1920x1080}; N=${3:-9}      # give runs that go side by side different numbers
export DISPLAY=:$N SHOTS=/src/shots; mkdir -p $SHOTS
T=/tmp/stage$N; L=/tmp/log$N; mkdir -p $T/up $T/wk $T/root
mount -t overlay -o lowerdir=/work/custom:/work/base,upperdir=$T/up,workdir=$T/wk overlay $T/root 2>/dev/null ||
  { mount -t tmpfs tmpfs $T; mkdir -p $T/up $T/wk $T/root; mount -t overlay -o lowerdir=/work/custom:/work/base,upperdir=$T/up,workdir=$T/wk overlay $T/root; }
R=$T/root
mount -t proc proc $R/proc; mount --rbind /dev $R/dev; mount --rbind /sys $R/sys; mount -t tmpfs tmpfs $R/run; mount -t tmpfs tmpfs $R/tmp
mkdir -p /tmp/.X11-unix $R/tmp/.X11-unix $R/run/user/1000 $R/run/systemd/resolve; chmod 1777 /tmp/.X11-unix $R/tmp; mount --bind /tmp/.X11-unix $R/tmp/.X11-unix
cp /etc/resolv.conf $R/run/systemd/resolve/stub-resolv.conf
grep -q '^# needs fakes' $STEPS && bash /src/tests/fakes.sh $R $(sed -n 's/^# needs fakes //p' $STEPS)
# an empty desktop, unless the steps ask for more: "# first start" keeps the welcome tour, "# with shell" opens the terminal
grep -q '^# first start' $STEPS || { mkdir -p $R/home/user/.config/ziggurat; touch $R/home/user/.config/ziggurat-setup-done; grep -q '^# with shell' $STEPS || echo open-shell=0 > $R/home/user/.config/ziggurat/settings; chown -R 1000:1000 $R/home/user/.config; }
chown 1000:1000 $R/run/user/1000; chmod 700 $R/run/user/1000
Xvfb :$N -screen 0 ${SIZE}x24 -nolisten tcp -noreset >$L.xvfb 2>&1 & XPID=$!
for i in $(seq 50); do [ -S /tmp/.X11-unix/X$N ] && break; sleep 0.1; done
as_user() { chroot $R /usr/sbin/runuser -u user -- env -i HOME=/home/user USER=user LOGNAME=user SHELL=/bin/bash LANG=C.UTF-8 DISPLAY=:$N ASAN_OPTIONS=detect_leaks=0 XDG_RUNTIME_DIR=/run/user/1000 PATH=/usr/local/bin:/usr/bin:/bin "$@"; }
as_user dbus-run-session -- bash -c 'echo "export DBUS_SESSION_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS" > /tmp/bus; exec ziggurat-session' > $L.session 2>&1 &
sleep 5
go() { local c; printf -v c '%q ' "$@"; as_user bash -c ". /tmp/bus; export ZIG_SCALE=\$(cat /tmp/scale 2>/dev/null) ZIG_KEYBOARDS=us,ru XCURSOR_THEME=Ziggurat XCURSOR_SIZE=32 GTK_THEME=Ziggurat MOZ_LEGACY_PROFILES=1 XDG_CURRENT_DESKTOP=Ziggurat ASAN_OPTIONS=detect_leaks=0; [ -n \"\$ZIG_SCALE\" ] || unset ZIG_SCALE; cd; $c" 2>&1 | sed -u "s#^#[$2] #" >>$L.apps & }
shot() { import -window root $SHOTS/$1.png; }
where() { eval "$(xwininfo -id $(win "$1") | sed -n 's/.*Absolute upper-left X: *\(-*[0-9]*\)/X=\1/p;s/.*Absolute upper-left Y: *\(-*[0-9]*\)/Y=\1/p;s/.*Width: *\([0-9]*\)/WIDTH=\1/p;s/.*Height: *\([0-9]*\)/HEIGHT=\1/p')"; }
wshot() { where "$2"; import -window root -crop $((WIDTH+56))x$((HEIGHT+64))+$((X-20))+$((Y-24)) +repage $SHOTS/$1.png; }
at() { where "$1"; click $((X+$2*2)) $((Y+$3*2)) ${4:-1} ${5:-0.4}; }   # click at a spot (in fat pixels) inside a window
click() { xdotool mousemove $1 $2; sleep 0.15; xdotool click ${3:-1}; sleep ${4:-0.4}; }
key() { xdotool key --delay 60 "$@"; sleep 0.3; }
type_() { xdotool type --delay 25 "$1"; sleep 0.2; }
win() { xdotool search --name "$1" 2>/dev/null | tail -1; }
. $STEPS
echo "--- xvfb"; tail -5 $L.xvfb; echo "--- session"; tail -15 $L.session; echo "--- apps"; tail -${APPLINES:-15} $L.apps 2>/dev/null
kill $XPID; sleep 0.3; exit 0
