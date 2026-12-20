#!/usr/bin/env python3
"""Хронологія ЛР5 з docs/captures/lab5-run.vcd.gz: пакети I2C (IMU, BMP180), обмін SPI з microSD,
CS і фронти події (BTN) у заданому вікні.
    python3 tools/plot_lab5.py docs/captures/lab5-run.vcd.gz out.png T0_s T1_s "Заголовок"
"""
import sys
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from vcd_lab5 import parse, pulses


def bursts(edges, t0, t1, gap=1e6):
    out = []
    for t, _ in edges:
        if not (t0 <= t <= t1):
            continue
        if out and t - out[-1][1] < gap:
            out[-1][1] = t
        else:
            out.append([t, t])
    return out


path, png, a, b = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4])
title = sys.argv[5] if len(sys.argv) > 5 else ''
t0, t1 = a * 1e9, b * 1e9
ev = parse(path)
rows = [('I²C SCL', bursts(ev['SCL'], t0, t1), '#2b6cb0'),
        ('SPI SCK (microSD)', bursts(ev['SCK'], t0, t1, 0.3e6), '#c05621'),
        ('CS microSD = 0', [[s, e] for s, e in pulses(ev['CS'], 0) if e > t0 and s < t1], '#2f855a'),
        ('подія (BTN ↑)', [[t, t + 0.05e9 * 0 + 0.3e6] for t, v in ev['BTN'] if v == 1 and t0 <= t <= t1], '#c53030')]
fig, ax = plt.subplots(figsize=(10, 3.2))
for i, (name, bs, col) in enumerate(rows):
    y = len(rows) - 1 - i
    for s, e in bs:
        ax.broken_barh([((max(s, t0) - t0) / 1e6, max((min(e, t1) - max(s, t0)) / 1e6, 0.25))], (y + 0.15, 0.7), facecolors=col)
ax.set_yticks([len(rows) - 1 - i + 0.5 for i in range(len(rows))])
ax.set_yticklabels([r[0] for r in rows])
ax.set_xlabel(f'мс від {a:.3f} с симуляції')
ax.set_xlim(0, (t1 - t0) / 1e6)
ax.set_title(title, fontsize=10)
ax.grid(axis='x', alpha=0.3)
fig.tight_layout()
fig.savefig(png, dpi=150)
