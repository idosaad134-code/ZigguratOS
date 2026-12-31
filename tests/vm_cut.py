# The power fails during the very first start, again and again, while the stick is being prepared. It must still save files afterwards.
def writes(v):
    return next((b['stats']['wr_operations'] for b in v.qmp('query-blockstats') if b.get('device') == 'stick'), 0)


for i, k in enumerate((3, 25, 90, 180)):
    v = VM('cut', mem=1100, keep=i > 0, windows=False)
    time.sleep(6); v.key('ret')
    end = time.time() + 25
    while writes(v) < k and time.time() < end:
        time.sleep(0.001)
    n = writes(v)
    v.stop()
    v.say('power cut after %d writes, partitions on the stick: %d' % (n, run('sfdisk', '-l', '-q', '-o', 'device', v.d + '/stick.img').count('stick.img')))
v = VM('cut', mem=1200, keep=True)
time.sleep(6); v.key('ret')
if v.wait_shell():
    v.sh('cat /run/ziggurat/nosave; findmnt -no SOURCE,FSTYPE,SIZE /run/ziggurat/save || echo NOTHING IS "SAVED"')
    v.say('writes in this start: %d' % writes(v))
    v.sh('echo hello > /home/user/kept.txt; systemctl poweroff', timeout=2, quiet=True); v.wait_off()
v.stop()
print(run('sfdisk', '-l', '-q', v.d + '/stick.img'))
