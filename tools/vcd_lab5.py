#!/usr/bin/env python3
"""Розбір запису логічного аналізатора ЛР5 (docs/captures/lab5-run.vcd.gz).
Канали з заголовка VCD: SCL, SDA, SCK, MISO, MOSI, CS, UART_TX, BTN.
Знаходить вікна запису блоку на microSD (CS низький > 0,5 с), пакети I2C і розподіл
їхніх періодів усередині вікна, а також фронти події (BTN) відносно пакетів I2C.
    python3 tools/vcd_lab5.py docs/captures/lab5-run.vcd.gz
"""
import gzip
import statistics as st
import sys


def parse(path):
    ids, ev, t = {}, {}, 0
    with gzip.open(path, 'rt') as f:
        for line in f:
            if line.startswith('$var'):
                p = line.split(); ids[p[3]] = p[4]; ev[p[4]] = []
            elif line.startswith('#'):
                t = int(line[1:])
            elif line[:1] in '01' and len(line) > 1 and line[1:].strip() in ids:
                ev[ids[line[1:].strip()]].append((t, int(line[0])))
    return ev


def pulses(e, lvl):
    out, s, last = [], None, None
    for t, v in e:
        if v == last:
            continue
        last = v
        if v == lvl:
            s = t
        elif s is not None:
            out.append((s, t)); s = None
    return out


def bursts(scl, gap=2e6):
    out, s, p = [], scl[0], scl[0]
    for x in scl[1:]:
        if x - p > gap:
            out.append((s, p)); s = x
        p = x
    out.append((s, p))
    return out


if __name__ == '__main__':
    ev = parse(sys.argv[1])
    wr = [(a, b) for a, b in pulses(ev['CS'], 0) if b - a > 5e8]
    print('Вікна CS низький > 0,5 с (початок с, тривалість с):', [(round(a / 1e9, 3), round((b - a) / 1e9, 3)) for a, b in wr])
    bs = bursts([x for x, _ in ev['SCL']])
    sck = [x for x, _ in ev['SCK']]
    rises = [x for x, v in ev['BTN'] if v == 1]
    for a, b in wr:
        if b - a < 8e9:
            continue
        w = [(s, e) for s, e in bs if a <= s <= b]
        per = [(w[i + 1][0] - w[i][0]) / 1e6 for i in range(len(w) - 1)]
        print(f'Запис {a/1e9:.3f}..{b/1e9:.3f} с: пакетів I2C {len(w)}, період мс min/avg/max {min(per):.2f}/{st.mean(per):.2f}/{max(per):.2f}, '
              f'фронтів SCK {sum(1 for x in sck if a <= x <= b)}, фронтів події {sum(1 for x in rises if a <= x <= b)}')
        ev_in = [x for x in rises if a <= x <= b]
        if len(ev_in) > 3:
            x0 = ev_in[3]
            print(f'  подія {x0/1e9:.6f} с; пакети I2C поруч (мкс відносно події):')
            for s, e in bs:
                if x0 - 30e6 <= s <= x0 + 60e6:
                    print(f'    {round((s - x0) / 1e3)} .. {round((e - x0) / 1e3)}')
