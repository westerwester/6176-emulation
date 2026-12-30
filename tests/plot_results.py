#!/usr/bin/env python3
"""Plots the CSV files written by V76DspTests into one overview figure.
usage: python3 tests/plot_results.py <measurement folder>"""
import csv, sys, os
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

folder = sys.argv[1] if len(sys.argv) > 1 else "docs/measurements"
C = ["#257de0", "#f47230", "#00b894", "#f2a600", "#ee7fac", "#008a17"]   # categorical, fixed order
DASH = ["-", "--", "-.", ":", (0, (5, 1, 1, 1)), (0, (3, 1))]                # secondary encoding
INK, INK2, GRID = "#191919", "#666666", "#e6e6e6"

def read(name):
    with open(os.path.join(folder, name)) as f:
        rows = list(csv.reader(f))
    def conv(x):
        try:
            return float(x)
        except ValueError:
            return x
    return rows[0], [[conv(x) for x in r] for r in rows[1:]]

def col(rows, i):
    return [r[i] for r in rows]

def style(ax, title, xl, yl):
    ax.set_title(title, loc="left", fontsize=11, color=INK, fontweight="bold")
    ax.set_xlabel(xl, color=INK2, fontsize=9)
    ax.set_ylabel(yl, color=INK2, fontsize=9)
    ax.grid(True, color=GRID, linewidth=0.8)
    for s in ("top", "right"):
        ax.spines[s].set_visible(False)
    for s in ("left", "bottom"):
        ax.spines[s].set_color("#bbbbbb")
    ax.tick_params(colors=INK2, labelsize=8)

def lines(ax, x, ys, names):
    for i, (y, n) in enumerate(zip(ys, names)):
        ax.plot(x, y, color=C[i % len(C)], linestyle=DASH[i % len(DASH)], linewidth=2, label=n)
    ax.legend(fontsize=8, frameon=False, labelcolor=INK)

fig, axs = plt.subplots(3, 2, figsize=(14, 13.5))
fig.patch.set_facecolor("white")

# 1 frequency response
h, r = read("frequency_response.csv")
ax = axs[0][0]
lines(ax, col(r, 0), [col(r, 1), col(r, 4), col(r, 5)], ["Tube preamp (line)", "FET limiter (ratio 1, no GR)", "Full strip, 600R load"])
ax.set_xscale("log"); ax.set_ylim(-3, 1); ax.set_xlim(10, 22000)
style(ax, "Frequency response re 1 kHz (spec: 20 Hz-20 kHz within 1 dB)", "Hz", "dB")

# 2 EQ curves
h, r = read("eq_curves.csv")
ax = axs[0][1]
lines(ax, col(r, 0), [col(r, 1), col(r, 2), col(r, 3), col(r, 5), col(r, 6), col(r, 7)],
      ["Low 70 Hz +9", "Low 100 Hz +9", "Low 200 Hz +9", "High 4.5 kHz +9", "High 7 kHz +9", "High 10 kHz +9"])
ax.set_xscale("log"); ax.set_xlim(15, 22000); ax.set_ylim(-1, 10)
style(ax, "Shelving EQ (inside the output-stage feedback loop)", "Hz", "dB")

# 3 THD vs level
h, r = read("thd.csv")
ax = axs[1][0]
cases = ["610_line_gain0", "610_line_gain+10", "610_mic_gain+10_hot", "1176_4to1_slow", "1176_ABI_fastest"]
names = ["Preamp, line, gain 0", "Preamp, gain +10", "Preamp, mic, gain +10 (hot)", "Limiter 4:1, slow release", "Limiter ALL, fastest"]
for i, (c, n) in enumerate(zip(cases, names)):
    rows = [x for x in r if x[0] == c]
    ax.plot([x[1] for x in rows], [x[2] for x in rows], color=C[i], linestyle=DASH[i], linewidth=2, marker="o", markersize=5, label=n)
ax.set_yscale("log")
ax.axhline(0.5, color=INK2, linewidth=1, linestyle=":")
ax.text(-14.5, 0.56, "1176 spec: < 0.5 % with limiting", fontsize=8, color=INK2)
ax.legend(fontsize=8, frameon=False, loc="upper left", bbox_to_anchor=(0.0, 0.67))
style(ax, "THD at 1 kHz vs input level", "input (dBFS peak)", "THD (%)")

# 4 static curves
h, r = read("static_curves.csv")
ax = axs[1][1]
lines(ax, col(r, 0), [col(r, i) for i in range(1, 6)], ["4:1", "8:1", "12:1", "20:1", "All buttons"])
style(ax, "Static compression curves (input -12 dB, output -20 dB)", "input (dBFS)", "output (dBFS)")

# 5 attack / release
h, r = read("attack_release.csv")
ax = axs[2][0]
t = col(r, 0)
lines(ax, t, [col(r, 4), col(r, 5), col(r, 6)], ["Release knob 1 (1.1 s)", "Release knob 4", "Release knob 7 (50 ms)"])
ax.set_xlim(0, 2500)
style(ax, "Release from ~12 dB gain reduction (5 kHz burst ends at 50 ms)", "ms", "gain reduction (dB)")
ax.legend(fontsize=8, frameon=False, loc="upper right")
ins = ax.inset_axes([0.52, 0.22, 0.45, 0.42])
na = [x for x in r if x[0] <= 10.0]
for i, (k, n) in enumerate([(1, "Attack 1"), (2, "Attack 4"), (3, "Attack 7")]):
    ins.plot([x[0] for x in na], [x[k] for x in na], color=C[i], linestyle=DASH[i], linewidth=1.8, label=n)
ins.set_xlim(0, 4); ins.tick_params(labelsize=7, colors=INK2); ins.grid(True, color=GRID)
ins.set_title("attack, ms from burst onset (incl. ~0.8 ms up-sampler delay)", fontsize=7.5, color=INK2)
ins.legend(fontsize=7, frameon=False)

# 6 aliasing
h, r = read("aliasing.csv")
ax = axs[2][1]
for i, sc in enumerate(["typical", "extreme"]):
    rows = [x for x in r if x[0] == sc]
    ax.plot([x[1] for x in rows], [x[2] for x in rows], color=C[i], linestyle=DASH[i], linewidth=2, marker="o", markersize=6,
            label="typical vocal setting" if sc == "typical" else "extreme drive (mic, gain +10, ALL)")
ax.set_xscale("log", base=2); ax.set_xticks([1, 2, 4, 8, 16]); ax.set_xticklabels(["1x", "2x", "4x", "8x", "16x"])
ax.legend(fontsize=8, frameon=False)
style(ax, "Aliasing vs oversampling (7.35 kHz tone, 48 kHz)", "oversampling", "non-harmonic energy re fundamental (dB)")

fig.suptitle("V76 Vintage Channel Strip - DSP measurements (offline, measured on the plug-in's DSP engine)", fontsize=13, color=INK, x=0.01, ha="left")
fig.tight_layout(rect=(0, 0, 1, 0.97))
out = os.path.join(folder, "measurements_overview.png")
fig.savefig(out, dpi=110)
print("wrote", out)
