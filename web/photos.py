# Photographs of the running app for the web page. The app starts without sound and without the focus, and takes its orders from here.   python3 web/photos.py FOLDER
import subprocess, sys, threading, time

folder = sys.argv[1]
app = subprocess.Popen(
    ['build/Keystone.app/Contents/MacOS/Keystone', '--orders', '--window', '1600', '900'],
    stdin=subprocess.PIPE,
    stdout=subprocess.DEVNULL,
    stderr=subprocess.PIPE,
    text=True,
)
said = []
threading.Thread(target=lambda: said.extend(iter(app.stderr.readline, '')), daemon=True).start()


def do(*orders):  # a number is a pause in seconds
    for o in orders:
        if isinstance(o, str):
            app.stdin.write(o + '\n')
            app.stdin.flush()
        else:
            time.sleep(o)


for _ in range(120):  # until the film runs
    do('say', 0.25)
    if any(l.startswith('panel') and float(l.split()[3]) > 0.2 for l in list(said)):
        break
else:
    sys.exit('the app did not start')
chord = (55, 64, 67, 72)
do(
    'go 1',
    3,
    'click .3 .5',
    1,
    'panel 4',
    1,
    *(f'note {k} 1' for k in chord),
    1.9,
    f'shot {folder}/sound.png',
    0.5,
    *(f'note {k} 0' for k in chord),
)
do('go 8', 3, 'panel 1', 0.5, 'work .62', 4, f'shot {folder}/build.png', 0.5)
do('go 3', 3, 'panel 2', 'candles 1', 'hour 22', 6, f'shot {folder}/light.png', 0.5)
do('go 7', 1.5, 'panel 3', 16, f'shot {folder}/weight.png', 1, 'quit')
sys.exit(app.wait(20))
