"""Uses the running app as a visitor would, and checks what it says about itself.
The app starts without sound and without the focus.   python3 test/app.py [film panels clicks sizes small ends]"""

import os, re, subprocess, sys, tempfile, threading, time

os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
wrong = 0


class App:
    def __init__(self, w=1280, h=720, *more):
        self.said = []
        self.p = subprocess.Popen(
            ['build/Keystone.app/Contents/MacOS/Keystone', '--orders', '--window', str(w), str(h), *more],
            stdin=subprocess.PIPE,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
            text=True,
        )
        threading.Thread(target=lambda: self.said.extend(iter(self.p.stderr.readline, '')), daemon=True).start()

    def do(self, *orders):  # a number is a pause in seconds
        for o in orders:
            if isinstance(o, str):
                self.p.stdin.write(o + '\n')
                self.p.stdin.flush()
            else:
                time.sleep(o)

    def say(self):  # its state, as one line of names and values
        n = len(self.said)
        self.do('say')
        for _ in range(200):
            time.sleep(0.01)
            for l in [l for l in self.said[n:] if l.startswith('panel')]:
                g = {
                    k: float(v)
                    for k, v in re.findall(
                        r'\b(panel|film|work|fall|forces|slice|taken|building|plays|bar) (-?[\d.]+)', l
                    )
                }
                m = re.search(r'music (\d) (-?[\d.]+)', l)
                g.update(
                    music=int(m[1]),
                    at=float(m[2]),
                    away=' away' in l,
                    stone=re.search(r'tag (.*?) /', l)[1].strip(),
                    pace=float(re.search(r'([\d.]+) pictures', l)[1]),
                    held=float(re.search(r'([\d.]+) GB', l)[1]),
                    inner=int(re.search(r'inner height (\d+)', l)[1]),
                )
                return g
        sys.exit('the app does not answer')

    def ready(self):
        for _ in range(400):
            if self.say()['film'] > 0.2:
                return self
            time.sleep(0.1)
        sys.exit('the film does not start')

    def take(self):  # takes the flying buttresses away, as soon as the recording of the fall has arrived
        for _ in range(100):
            self.do('take', 0.2)
            if self.say()['taken']:
                return
        sys.exit('the fall does not arrive')

    def end(self):
        self.do('quit')
        t = time.time()
        self.p.wait(30)
        return time.time() - t, self.p.returncode

    def clicks(self):  # how many of 24 clicks on stones get an answer
        hits = 0
        for i in range(24):
            self.do(f'click {0.2 + 0.12 * (i % 6):.3f} {0.25 + 0.5 * (i // 6) / 3:.3f}', 0.16)
            hits += self.say()['stone'] != ''
        return hits


def check(what, ok, more=''):
    global wrong
    wrong += not ok
    print(f'  {"ok   " if ok else "WRONG"} {what}  {more}', flush=True)


def film():
    a = App()
    a.do(1.2, 'tap 640 360', 0.3, 'tap 640 360', 0.3, 'tap 300 300')
    a.ready()
    a.do(0.6)
    s = a.say()
    check('clicks while the church loads change nothing', s['plays'] == 1 and s['panel'] == 0)
    a.do(0.5)
    check('the controls appear', a.say()['bar'] > 0.9)
    a.do('tap 640 500', 0.6)
    s = a.say()
    check(
        'a click on the picture stops the film and shows the controls',
        s['plays'] == 0 and s['bar'] > 0.9 and not s['away'],
    )
    a.do('tap 640 500', 0.4)
    check('a second click plays it', a.say()['plays'] == 1)
    a.do('tap 420 172', 0.3, 'tap 860 110', 0.4)
    check('a click between the buttons does nothing', a.say()['plays'] == 1)
    a.do('film 30', 1.0)
    s = a.say()
    check(
        'music and picture run together',
        s['music'] == 1 and abs(s['film'] - s['at']) < 0.12,
        f'{s["film"]} s and {s["at"]} s',
    )
    a.do('unplug', 0.05)
    u = a.say()
    a.do(1.5)
    s = a.say()
    check(
        'other headphones: picture and music go on together',
        s['music'] == 1 and s['film'] > u['film'] + 1.2 and abs(s['film'] - s['at']) < 0.12,
        f'{s["film"]} s and {s["at"]} s',
    )
    a.do('hide 1', 1.4)
    s = a.say()
    check('H takes the controls away', s['away'])
    a.do('tap 700 38', 0.5)
    s = a.say()
    check('where no control is seen, a click goes to the picture', s['panel'] == 0 and s['plays'] == 0)
    a.do('hide 0', 0.6)
    s = a.say()
    check('H brings them back', s['bar'] > 0.9 and not s['away'])
    a.do('space', 'film 147.5', 1.2)
    check('the film shows the forces', a.say()['forces'] == 1)
    a.do('turn 0.02 0', 0.3)
    s = a.say()
    check('who leaves the film there gets the forces panel', s['panel'] == 3 and s['forces'] == 1)
    a.do('panel 2', 1)
    s = a.say()
    check('another panel takes the forces away', s['forces'] == 0 and s['slice'] == 0)
    a.end()


def panels():
    a = App().ready()
    a.do('film 20', 0.5, 'panel 2', 0.5, 'space', 0.5)
    u = a.say()
    a.do(0.5)
    s = a.say()
    check(
        'the light panel completes the church, and Space stops this',
        u['work'] < 1 and s['work'] == u['work'],
        s['work'],
    )
    a.do('space', 1)
    check('Space again: the work goes on', a.say()['work'] > s['work'])
    a.do('panel 0', 1, 'film 20', 0.5, 'panel 1', 0.3)
    u = a.say()
    a.do(0.5)
    s = a.say()
    check('after a visit to the film the work stands still', s['building'] == 0 and s['work'] == u['work'])
    a.do('panel 0', 1, 'film 100', 0.5, 'panel 2', 0.5, 'space', 0.5)
    s = a.say()
    check('Space leaves a complete church standing', s['work'] == 2 and s['building'] == 0)
    a.do('panel 0', 'panel 4', 1)
    check('a quick second choice of a panel counts', a.say()['panel'] == 4)
    a.do('go 7', 1, 'panel 3', 0.5, 'take', 2.2)
    s = a.say()
    check('the fall runs', s['taken'] == 1 and s['fall'] > -1, f'{s["fall"]} s')
    a.do('panel 1', 0.3, 'space', 1)
    s = a.say()
    check(
        'Play in the building panel builds, also during the fall',
        s['building'] == 1 and s['taken'] == 0 and s['work'] < 0.1,
    )
    a.end()


def clicks():
    a = App().ready()
    a.do('panel 2', 'go 1', 1.5)
    n = a.clicks()
    check('every click on a stone gets an answer', n == 24, f'{n} of 24')
    a.do('go 8', 1.5, 'click .05 .6', 0.2)
    house = a.say()['stone']
    a.do('click .05 .45', 0.2)
    ground = a.say()['stone']
    check(
        'the town and the ground have names too',
        house == 'House in the town' and ground == 'Ground',
        f'{house}, {ground}',
    )
    a.do('picture /nowhere/at/all.png', 14)
    s = a.say()
    check('a picture that cannot be saved does no harm', s['pace'] > 5, f'{s["pace"]} pictures a second')
    a.end()


def sizes():
    for w, h in ((901, 601), (1001, 777), (821, 521), (1700, 420)):
        a = App(w, h).ready()
        a.do('panel 2', 'go 1', 1.2, 'inner 0', 1.5, 'inner 3', 1, 'inner 0', 1)
        n = a.clicks()
        check(
            f'a window of {w} x {h} points',
            n >= 22 and not any('filter' in l for l in a.said),
            f'{n} of 24 clicks answered',
        )
        a.end()


def tour(a, pause):  # what the app says about itself in all kinds of scenes
    for orders in (
        ('film 1',),
        ('film 88',),
        ('panel 2', 'go 1'),
        ('panel 0', 'film 2'),
        ('panel 3', 'go 7'),
        ('take',),
        ('panel 4',),
        ('panel 1', 'work .5'),
    ):
        a.do(*orders)
        for _ in range(12):
            a.do(pause)
            s = a.say()
            yield s['held'], s['inner'], 99
        yield s['held'], s['inner'], s['pace']


def small():
    # a Mac with 16 GB of memory, whose graphics may hold 11.4 GB
    a = App(1920, 1080, '--small').ready()
    a.do(6)
    most = max(held for held, _, _ in tour(a, 0.2))
    check('a Mac with 16 GB can hold every scene', most < 11.4, f'{most:.1f} GB')
    a.end()
    # a chip that needs seven times as long, as one with 10 graphics cores may
    a = App(1264, 711, '--small', '--slow', '7').ready()
    all = list(tour(a, 0.35))
    least, coarse = min(pace for _, _, pace in all), min(inner for _, inner, _ in all)
    check('a slow chip gets a coarser picture', coarse < 330, f'{coarse} lines')
    check('and shows every scene', least > 7, f'at least {least:.0f} pictures a second')
    a.end()


def ends():
    for t in (0.05, 0.4, 1.0, 1.6, 2.2, 2.8, 3.2, 3.6, 4.2):
        a = App()
        a.do(t)
        d, c = a.end()
        check(f'quit {t} s after the start', c == 0 and d < 1.4, f'{d:.2f} s')
    a = App().ready()
    a.do('panel 4', 0.5, 'note 60 1', 'note 64 1', 'note 67 1', 0.5)
    d, c = a.end()
    check('quit while the organ sounds', c == 0 and d < 1, f'{d:.2f} s')
    a = App().ready()
    a.do('go 7', 0.5, 'panel 3', 1)
    a.take()
    a.do(3)
    s = a.say()
    d, c = a.end()
    check('quit while stones fall', s['fall'] > 0 and c == 0 and d < 1, f'{s["fall"]:.1f} s into the fall, {d:.2f} s')
    with tempfile.TemporaryDirectory() as folder:
        a = App().ready()
        a.do('go 2', 1.5, f'picture {folder}/a.png', 0.1)
        d, c = a.end()
        check(
            'quit while a picture is calculated: it is saved',
            c == 0 and d < 3 and os.path.exists(folder + '/a.png'),
            f'{d:.2f} s',
        )
    a = App().ready()
    a.do(
        'go 7',
        0.4,
        'panel 3',
        0.6,
        'take',
        1.5,
        'panel 0',
        0.5,
        'film 30',
        0.3,
        'reel 1',
        0.3,
        'panel 3',
        0.4,
        'take',
        0.4,
        'work 0',
        0.5,
        'work 2',
        0.3,
        'work 1.3',
        0.2,
        'take',
        0.4,
        'panel 1',
        0.2,
        'space',
        1,
        'click .5 .5',
        0.2,
        'hour 0',
        0.4,
        'hour 24',
        0.3,
        'candles 1',
        0.3,
        'slice 0',
        0.3,
        'slice 1',
        0.3,
        'forces 0',
        0.5,
    )
    s = a.say()
    check('changes at bad moments', s['pace'] > 20, f'{s["pace"]} pictures a second')
    d, c = a.end()
    check('and then it ends', c == 0 and d < 1, f'{d:.2f} s')


for name in sys.argv[1:] or ['film', 'panels', 'clicks', 'sizes', 'small', 'ends']:
    print(name + ':')
    globals()[name]()
print(wrong, 'wrong')
sys.exit(wrong > 0)
