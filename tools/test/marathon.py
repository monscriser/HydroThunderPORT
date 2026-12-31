"""marathon.py <bench folder> <copy of the game> <new name> <races> <mode> [cvars]: one process races track after track.

The pilot drives (ht_test_pilot), HT_TEST_FINISH ends each race after RACE seconds, and this script answers the menus and goes to the
next track. Every 10 s it notes the memory of the process. Stability only: no speed is measured. It ends with the tracks raced, the
memory at the same moment of each race, and what the log says of errors. Closes only the process it started.
EVENT=ring|gauntlet|championship|split races those instead, SECONDS each (45); FIRST=<n> starts at the nth of the list; PLAYERS=2..4 for split."""
import os, re, subprocess, sys, time, glob

EVENT = os.environ.get('EVENT', 'race'); FIRST = int(os.environ.get('FIRST', 0)); PLAYERS = int(os.environ.get('PLAYERS', 4)) if EVENT == 'split' else 1
RACE = int(os.environ.get('SECONDS', 100 if EVENT == 'race' else 45)); MARK = 60 if RACE > 70 else RACE - 12
bench, kd, name, races, mode = sys.argv[1:6]
cvars = sys.argv[6] if len(sys.argv) > 6 else ''
os.chdir(bench)
if os.path.exists(name): sys.exit(name + ' exists')
pad = os.path.join(kd, 'ht_test_input.txt')
def hold(*fields):
    for _ in range(20):
        try:
            with open(pad, 'w') as f: f.write(' '.join(map(str, fields)))
            return
        except OSError: time.sleep(.05)
def press(button):
    hold(button, 0, 0, 0, 0, 0, 0, 0); time.sleep(.2); hold(*[0] * 8)
def pads(buttons, gas=0):  # the same of every player asked for: {player: buttons}
    b = [buttons.get(i, 0) for i in range(4)]
    hold(b[0], gas, b[1], gas, 0, 0, 0, 0, b[2], gas, 0, 0, b[3], gas, 0, 0)
def tap(button, player=0, after=.45):
    pads({player: button}); time.sleep(.2); pads({}); time.sleep(after)
def everybody(button):
    for i in range(PLAYERS): tap(button, i)
env = dict(os.environ, KD=kd, KM='' if mode == 'reworked' else mode, HT_TEST_FINISH='%s:%d%s' % ('0' if EVENT != 'race' else '1', RACE, ':1' if EVENT == 'championship' else ''), HT_TEST_PLAYERS=str(PLAYERS))
PHOTO = int(os.environ.get('PHOTO', '12000'))  # ms between pictures
plan = 'Fpolled buttons=0,Ftrack list changed,w14000,J0,w5000,J0,w5500,J0,w6500,J0,w5000,J0' + ',w25000,P' * (int(races) * 7)
if EVENT != 'race': plan = 'Fpolled buttons=0,Ftrack list changed' + (',w%d,P' % PHOTO) * (int(races) * 108000 // PHOTO + 12)
before = set(glob.glob(kd + '/logs/*'))
shell = subprocess.Popen(['powershell.exe', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', 'run_k.ps1', name, plan,
                          ';ht_test_pilot=1;ht_test_pilot_speed=60;fps_limit=60;ht_analyzer=1;ht_cheat_intro=true' + cvars],
                         env=env, stdout=open(name + '.out', 'w'), stderr=subprocess.STDOUT)
exe = os.path.abspath(os.path.join(kd, 'hydrothunder.exe')).lower()
def query():  # the game of this copy: pid and private bytes
    out = subprocess.run(['powershell.exe', '-NoProfile', '-c', "Get-Process hydrothunder -ea 0|%{\"$($_.Id)|$($_.PrivateMemorySize64)|$($_.HandleCount)|$($_.Path)\"}"],
                         capture_output=True, text=True).stdout
    for line in out.splitlines():
        p = line.split('|')
        if len(p) == 4 and os.path.abspath(p[3]).lower() == exe and (not last or int(p[0]) == last[0]):  # not one opened later in the same copy
            return int(p[0]), int(p[1]), int(p[2])
def log():
    new = sorted(set(glob.glob(kd + '/logs/*')) - before, key=os.path.getmtime)
    return ''.join(open(f, encoding='utf8', errors='ignore').read() for f in new)
def starts(): return re.findall(r'\[ht-track\][^\n]*event=enter track=(\S+)', log())
note = open(name + '.mem.csv', 'w'); note.write('s,race,private_mb,handles\n')
t0 = time.time(); done = 0; tracks = []; last = None; at_60 = []; fault = ''
def wait(seconds):
    global last, fault
    end = time.time() + seconds
    while time.time() < end:
        q = query()
        if q: last = q; note.write('%d,%d,%.1f,%d\n' % (time.time() - t0, done, q[1] / 1048576, q[2])); note.flush()
        elif last: fault = 'the game closed by itself'; return False
        time.sleep(max(0, min(5, end - time.time())))
    return True
alive = True
if EVENT != 'race':  # from the title to the list of that kind of event
    # Start until the title takes it: the texts of the add-on are put in again then (twice at the opening before). A copy the driver has nothing kept for
    # compiles every effect first, for some 100 s, and a busy computer shows the title late.
    limit = time.time() + 300
    while log().count('texts active') < 3 and time.time() < limit:  # looked at before each press: on the menu Start picks what is lit
        if 'polled buttons' in log(): tap(16)
        if not wait(5): break
    wait(8)  # the panel that loads the content
    if EVENT == 'split':
        tap(2, after=3); tap(4096, after=10)
        for i in range(1, PLAYERS): tap(4096, i, 3)
        tap(4096, after=6)
    else:
        tap(4096, after=6)
        for _ in range(['ring', 'gauntlet', 'championship'].index(EVENT) + 1): tap(2, after=.7)
        tap(4096, after=5)
def choose(n):  # the nth of the list of tracks, or of circuits: 11 tracks, then the next level of Ring Master
    for _ in range(12): tap(4)
    for _ in range(n % 11): tap(8)
    if EVENT == 'ring':
        tap(2)
        for _ in range(3): tap(4)
        for _ in range(n // 11 % 3): tap(8)
    tap(4096, after=4)
if EVENT != 'race' and EVENT != 'championship': choose(FIRST)
while alive and done < int(races):
    limit = time.time() + (150 if not done else 100)
    while len(starts()) <= done and time.time() < limit:
        if EVENT != 'race': everybody(4096)
        elif done: press(4096)
        if not (alive := wait(3)): break
    if not alive: break
    if len(starts()) <= done: fault = 'race %d did not start' % (done + 1); break
    done = len(starts()); tracks = starts()
    pads({}, 255)
    if not (alive := wait(MARK)): break
    at_60.append(last[1] / 1048576)
    print('%s %2d %-34s %7.0f MB %5d handles' % (name, done, tracks[-1][:34], at_60[-1], last[2]), flush=True)
    if not (alive := wait(RACE - MARK + 12)): break
    if done == int(races): break
    if EVENT == 'championship': pads({}); continue  # the button alone goes on to the next event, and to the next championship
    if EVENT == 'split':  # everybody closes a panel of their own; the end of the race says that the lobby is next
        ends = log().count('event=end'); limit = time.time() + 60
        while log().count('event=end') == ends and time.time() < limit:
            for i in reversed(range(PLAYERS)): tap(4096, i, 1.2)
        if not (alive := wait(5)): break
        tap(32768, after=4); choose(FIRST + done); continue
    for _ in range(5):
        press(4096)
        if not (alive := wait(3)): break
    if EVENT != 'race': choose(FIRST + done); continue
    for _ in range(12): press(4); time.sleep(.35)  # to the first of the list, whatever the save opens it at,
    for _ in range((done - 1) % 11): press(8); time.sleep(.45)  # and from there each race one further: from the 13th on, tracks seen before
    time.sleep(.6)
text = log()
errors = sorted({re.sub(r'^.*?\[error\]|\[t\d+\]', '', l)[:150] for l in text.splitlines() if '[error]' in l or '[critical]' in l})
if last and alive: subprocess.run(['taskkill', '/F', '/PID', str(last[0])], capture_output=True)
shell.wait(60)
open(name + '.log', 'w', encoding='utf8').write(text)
print('%s END races %d different %d %s errors %d' % (name, done, len(set(tracks)), fault or 'no fault', len(errors)))
for e in errors[:6]: print('   ', e)
