#!/usr/bin/env python3
"""Хронологія з VCD: активність I²C (задачі imu/baro), SPI (запис на microSD),
службові піни PB15 (довга операція) і PB14 (подія). Щільні шини показано
смугами активності (фронти ближче 1 мс одна до одної об'єднано).
    python3 tools/plot_timeline.py run.vcd out.png T0_s T1_s "Заголовок"
"""
import sys
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from vcd_timing import parse, pulses


def bursts(edges, t0, t1, gap=1e6):
    ts = [t for t, _ in edges if t0 <= t <= t1]
    out = []
    for t in ts:
        if out and t - out[-1][1] < gap:
            out[-1][1] = t
        else:
            out.append([t, t])
    return out


def main():
    path, png, a, b = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4])
    title = sys.argv[5] if len(sys.argv) > 5 else ''
    t0, t1 = a * 1e9, b * 1e9
    ev = parse(path)
    rows = [('I²C SCL\n(imu, baro)', bursts(ev['SCL'], t0, t1), '#2b6cb0'),
            ('SPI SCK\n(microSD)', bursts(ev['SCK'], t0, t1), '#c05621'),
            ('PB15\nдовга операція', [p for p in pulses(ev['PB15']) if p[1] >= t0 and p[0] <= t1], '#9c4221'),
            ('PB14\nподія→реакція', [p for p in pulses(ev['PB14']) if p[1] >= t0 and p[0] <= t1], '#2f855a')]
    fig, ax = plt.subplots(figsize=(12, 3.6), dpi=130)
    for i, (name, segs, col) in enumerate(rows):
        y = len(rows) - 1 - i
        for s, e in segs:
            s, e = max(s, t0), min(e, t1)
            w = max((e - s) / 1e6, (t1 - t0) / 1e6 / 1500)
            ax.broken_barh([((s - t0) / 1e6, w)], (y - 0.35, 0.7), facecolors=col)
    ax.set_yticks(range(len(rows)))
    ax.set_yticklabels([r[0] for r in rows][::-1], fontsize=9)
    ax.set_xlim(0, (t1 - t0) / 1e6)
    ax.set_xlabel(f'час від {a:.3f} с, мс')
    ax.grid(axis='x', alpha=0.3)
    ax.set_title(title, fontsize=10)
    fig.tight_layout()
    fig.savefig(png)


if __name__ == '__main__':
    main()
