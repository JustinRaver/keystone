#!/usr/bin/env python3
"""frames.py work|day n folder   The list of pictures for a slider of the page, in the words of `keystone --shots`."""

import sys

kind, n, to = sys.argv[1], int(sys.argv[2]), sys.argv[3]


def ramp(a, b, x):
    x = min(1, max(0, (x - a) / (b - a)))
    return x * x * (3 - 2 * x)


shots = []
for i in range(n):
    u = i / (n - 1)
    if kind == 'work':  # one year of weather while the church grows; the last picture is the finished church
        t = 0.025 + 0.975 * u if i < n - 1 else 2
        season = ramp(0.36, 0.52, u) * (1 - ramp(0.86, 0.95, u))
        snow = 0.95 * ramp(0.58, 0.70, u) * (1 - ramp(0.84, 0.93, u))
        shots.append(
            f'{to}/{i:03d}|-152,40,112|-22,31,2|fov=45 t={t:.4f} flight=.012 hour={9.4 + 7.4 * u:.3f} day={100 + 365 * u:.1f} cloud=.30 ctime={2500 + 700 * u:.1f} season={season:.3f} snow={snow:.3f} haze=.2'
        )
    else:  # one day in the nave, from sunrise to the light of the candles
        h = 5 + 18 * u
        candles = ramp(19.6, 20.9, h)
        dark = 1 - ramp(5, 7.2, h) + ramp(18.4, 20.2, h) * (1 - candles)
        shots.append(
            f'{to}/{i:03d}|-31.8,2.5,5.7|-32.6,6.8,-8|fov=88 hour={h:.4f} day=150 cloud=0 candles={candles:.3f} neutral={0.62 - 0.48 * candles:.3f} ev={-1.3 * dark:.3f} dust=1'
        )
print(';'.join(shots))
