# The real thing, arranged like the first picture.
v = VM('photo', mem=2700)
time.sleep(6); v.key('ret')
if v.wait_shell() and v.wait_desktop():
    time.sleep(3); v.type('dir\n'); time.sleep(0.5); v.type('calc 1920*1080\n')
    v.user('web "https://www.youtube.com/watch?v=aqz-KE-bpKQ" & sleep 0.2', quiet=True); time.sleep(12); v.key('k'); time.sleep(1); v.key('t'); time.sleep(3)
    v.user('zigui snake & sleep 1.5', quiet=True); v.key('right'); time.sleep(0.5); v.key('down'); time.sleep(0.35); v.key('right'); time.sleep(0.6); v.key('spc')
    time.sleep(14); v.key('meta_l'); time.sleep(0.9); v.shot('real-desktop')
v.stop()
