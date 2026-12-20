#!/usr/bin/env python3
"""Зменшує роздільність VCD з 1 нс до 100 нс і обрізає запис, щоб PulseView міг його відкрити.
Використання: downsample_vcd.py in.vcd out.vcd [тривалість_мс=700]"""
import sys

src, dst = sys.argv[1], sys.argv[2]
limit_ns = int(float(sys.argv[3]) * 1e6) if len(sys.argv) > 3 else 700_000_000
with open(src) as f, open(dst, "w") as o:
    for line in f:
        if line.startswith("$timescale"):
            o.write("$timescale 100ns $end\n")
            continue
        if line.startswith("#"):
            t = int(line[1:])
            if t > limit_ns:
                break
            o.write("#%d\n" % (t // 100))
            continue
        o.write(line)
