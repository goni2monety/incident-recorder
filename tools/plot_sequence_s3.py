#!/usr/bin/env python3
"""Діаграма послідовності сценарію S3 (подія B під час запису блоку на microSD).
Часи зліва — з запису логічного аналізатора (docs/captures/lab5-run.vcd.gz, подія в 22,0844 с);
час реакції Capture→Controller — з логу (evt_latency, alarm_react)."""
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

labels = {'ISR (тік)': 'ISR (тік)', 'Capture': 'Capture\nприор. 6', 'Bus': 'Bus\nприор. 5', 'Sensor': 'Sensor\nприор. 4', 'Controller': 'Controller\nприор. 3', 'Logger': 'Logger\nприор. 1'}
names = list(labels)
x = {n: i * 2.0 for i, n in enumerate(names)}
fig, ax = plt.subplots(figsize=(11, 6.4))
for n in names:
    ax.text(x[n], 0.4, labels[n], ha='center', va='bottom', fontsize=9, fontweight='bold')
    ax.plot([x[n], x[n]], [0, -14.2], color='#999', lw=0.8, ls='--')
msgs = [  # (y, from, to, text, час відносно події)
    (-1.0, 'Logger', 'Logger', 'LOG_STEP (8 Б по SPI)', '−22,5 мс (перший SCK)'),
    (-2.3, 'Sensor', 'Bus', 'BUS_REQ (IMU)', '−14,7 мс (початок пакета I²C)'),
    (-3.6, 'ISR (тік)', 'Capture', 'EVT_B (Q_NEW_FROM_ISR)', '0 (фронт події, 22,0844 с)'),
    (-4.6, 'Capture', 'Controller', 'ALARM_B', '+0,28…6,9 мс (evt_latency)'),
    (-5.9, 'Bus', 'Sensor', 'BUS_DONE', '+1,1 мс (кінець пакета I²C)'),
    (-7.2, 'Controller', 'Controller', 'реакція на подію', 'середнє +5,0 мс, max +17,6 мс'),
    (-8.5, 'Sensor', 'Bus', 'BUS_REQ (наступний IMU)', '+10,3 мс (початок пакета)'),
    (-9.8, 'Bus', 'Sensor', 'BUS_DONE', '+26,1 мс (кінець пакета)'),
    (-10.8, 'Sensor', 'Controller', 'SAMPLE_READY', '+26,1 мс'),
    (-12.1, 'Sensor', 'Bus', 'BUS_REQ (наступний IMU)', '+35,3 мс'),
    (-13.4, 'Logger', 'Logger', 'LOG_STEP … (SPI між пакетами I²C)', 'до +59,6 мс (останній SCK у вікні)'),
]
for y, a, b, t, tm in msgs:
    xa, xb = x[a], x[b]
    if a == b:
        ax.annotate('', xy=(xa + 0.05, y - 0.4), xytext=(xa + 0.05, y), arrowprops=dict(arrowstyle='->', connectionstyle='arc3,rad=-1.8', color='#2b6cb0'))
        ax.text(xa + 0.55, y - 0.2, t, fontsize=8, va='center')
    else:
        ax.annotate('', xy=(xb, y), xytext=(xa, y), arrowprops=dict(arrowstyle='->', color='#2b6cb0'))
        ax.text((xa + xb) / 2, y + 0.15, t, fontsize=8, ha='center', va='bottom')
    ax.text(-2.2, y, tm, fontsize=7.5, va='center', ha='left', color='#444')
ax.text(-2.2, 0.4, 'час відносно події', fontsize=8, fontweight='bold', va='bottom')
ax.set_xlim(-2.3, 11.5)
ax.set_ylim(-14.6, 1.8)
ax.axis('off')
ax.set_title('S3: подія B надходить, поки Logger пише блок на microSD', fontsize=10)
fig.tight_layout()
fig.savefig('docs/lab_5/img/sequence-s3.png', dpi=150)
