# Firefox, a real YouTube video, and whether its sound really comes out.
v = VM('web', mem=2700)
time.sleep(6); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    v.ready()
    v.sh('timedatectl | head -6; date')
    v.app('firef', 8); v.shot('y1-start')
    v.user('web "https://www.youtube.com/watch?v=aqz-KE-bpKQ&gl=US" & sleep 0.2'); time.sleep(11); v.shot('y2-youtube')
    v.key('k'); time.sleep(2); v.key('t'); time.sleep(6); v.shot('y3-playing'); time.sleep(2); v.shot('y4-playing')
    v.sh('pactl() { runuser -u user -- env XDG_RUNTIME_DIR=/run/user/1000 pactl "$@"; }; pactl list short sink-inputs; ps -eo pcpu,comm --sort=-pcpu | head -5; free -m | sed -n 2p; dmesg | grep -i "apparmor.*DENIED" | tail -3')
v.stop()
print(subprocess.run(['ffmpeg', '-hide_banner', '-i', v.wav, '-af', 'volumedetect', '-f', 'null', '-'], capture_output=True, text=True).stderr.split('Output')[-1][-420:])
