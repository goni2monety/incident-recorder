#!/usr/bin/env python3
"""Розбір VCD з логічного аналізатора Wokwi: тривалості імпульсів службових пінів,
вікна CS microSD і паузи на SCL. Використання:
    python3 tools/vcd_timing.py docs/captures/lab3-run.vcd.gz
Канали (diagram.json): D0 SCL, D1 SDA, D2 SCK, D3 MISO, D4 MOSI, D5 CS, D6 PB15 (довга операція), D7 PB14 (подія).
"""
import gzip
import sys

CH = {'D0': 'SCL', 'D1': 'SDA', 'D2': 'SCK', 'D3': 'MISO', 'D4': 'MOSI', 'D5': 'CS', 'D6': 'PB15', 'D7': 'PB14'}


def parse(path):
    ids, ev, order, t, k = {}, {}, [], 0, 1
    opener = gzip.open if path.endswith('.gz') else open
    with opener(path, 'rt') as f:
        for line in f:
            if line.startswith('$timescale'):
                ts = line.split()[1]
                k = {'1ns': 1, '10ns': 10, '100ns': 100, '1us': 1000}[ts]
            elif line.startswith('$var'):
                p = line.split()
                name = list(CH.values())[len(order)]   # порядок змінних = D0..D7
                order.append(name)
                ids[p[3]] = name
                ev[name] = []
            elif line.startswith('#'):
                t = int(line[1:]) * k
            elif line[:1] in ('0', '1') and len(line) > 1:
                ev[ids[line[1:].strip()]].append((t, int(line[0])))
    return ev


def pulses(edges, level=1):
    out, start, last = [], None, None
    for t, v in edges:
        if v == last:
            continue
        last = v
        if v == level:
            start = t
        elif start is not None:
            out.append((start, t))
            start = None
    return out


def stats(name, xs):
    if not xs:
        print(f'{name}: немає'); return
    xs = sorted(xs)
    p99 = xs[min(len(xs) - 1, int(len(xs) * 0.99))]
    print(f'{name}: n={len(xs)} min={xs[0]:.1f} avg={sum(xs)/len(xs):.1f} p99={p99:.1f} max={xs[-1]:.1f} мкс')


if __name__ == '__main__':
    ev = parse(sys.argv[1])
    stats('PB14 (подія → реакція)', [(b - a) / 1e3 for a, b in pulses(ev['PB14'])])
    stats('PB15 (довга операція)', [(b - a) / 1e3 for a, b in pulses(ev['PB15'])])
    stats('CS низький > 1 с (запис блоку)', [(b - a) / 1e3 for a, b in pulses(ev['CS'], 0) if b - a > 1e9])
    scl = [t for t, _ in ev['SCL']]
    gaps = [(b - a) / 1e3 for a, b in zip(scl, scl[1:]) if b - a > 30e6]
    stats('паузи SCL > 30 мс', gaps)
