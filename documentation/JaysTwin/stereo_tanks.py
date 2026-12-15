#!/usr/bin/env python3
"""Coherence and level of the two spring tanks of the stereo Twin (StereoTankExplore.cpp writes the tails).

Usage: stereo_tanks.py <directory with tails_*.txt> [--chart]
Prints the correlation, the mean coherence in three bands and the level of each side; writes
generated/jt_stereo_tanks.txt and, with --chart, renders jt_stereo_tanks.png next to this script
(documentation/Plot/PyConPlot.py). numpy only.
"""
import argparse
import pathlib
import subprocess
import sys

import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
RATE = 48000.0
WINDOW = 4096


def coherence(left, right):
    """Magnitude-squared coherence by Welch's method (Hann, 50 % overlap)."""
    window = np.hanning(WINDOW)
    hop = WINDOW // 2
    sll = srr = slr = 0
    for start in range(0, len(left) - WINDOW + 1, hop):
        a = np.fft.rfft(window * left[start:start + WINDOW])
        b = np.fft.rfft(window * right[start:start + WINDOW])
        sll = sll + np.abs(a) ** 2
        srr = srr + np.abs(b) ** 2
        slr = slr + a * np.conj(b)
    return np.abs(slr) ** 2 / (sll * srr)


def rms_db(x, rate, window_seconds=0.05):
    size = int(window_seconds * rate)
    blocks = x[: len(x) // size * size].reshape(-1, size)
    return 10 * np.log10(np.mean(blocks ** 2, axis=1) + 1e-20)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=pathlib.Path)
    parser.add_argument("--chart", action="store_true")
    args = parser.parse_args()
    plot = []
    freqs = np.fft.rfftfreq(WINDOW, 1 / RATE)
    keep = (freqs >= 40) & (freqs <= 16000)
    results = {}
    for name in ("matched", "individual"):
        data = np.loadtxt(args.directory / f"tails_{name}.txt")
        results[name] = (data[:, 0], data[:, 1])
    plot.append('@New plot: title="Coherence of the two reverb tails" labelx="frequency (Hz)" labely="coherence" '
                'logx=true hzticks=true miny=0 maxy=1.3')
    for name, (left, right) in results.items():
        coh = coherence(left, right)
        label = {"matched": "one tank twice", "individual": "two detuned tanks"}[name]
        plot.append(f"#{label}")
        plot += [f"{f:g} {c:.4f}" for f, c in zip(freqs[keep], coh[keep])]
        corr = np.corrcoef(left, right)[0, 1]
        bands = ", ".join(f"{lo}-{hi} Hz {np.mean(coh[(freqs >= lo) & (freqs < hi)]):.2f}"
                          for lo, hi in ((40, 500), (500, 2000), (2000, 8000)))
        print(f"{name}: correlation {corr:+.3f}, coherence {bands}")
    plot.append('@New plot: title="Level of each side\'s tail" labelx="time after the burst (s)" labely="dB" '
                'miny=-110 maxy=-30')
    for name, (left, right) in results.items():
        for side, signal in (("left", left), ("right", right)):
            if name == "matched" and side == "right":
                continue
            level = rms_db(signal, RATE)
            plot.append(f"#{name if name == 'individual' else 'one tank'} {side if name == 'individual' else ''}".rstrip())
            plot += [f"{0.05 * (i + 0.5):.3f} {v:.2f}" for i, v in enumerate(level)]
        print(f"{name}: rms left {10 * np.log10(np.mean(left ** 2)):.2f} dB, right "
              f"{10 * np.log10(np.mean(right ** 2)):.2f} dB")
    data = HERE / "generated" / "jt_stereo_tanks.txt"
    data.parent.mkdir(exist_ok=True)
    data.write_text("\n".join(plot) + "\n", encoding="ascii")
    if args.chart:
        subprocess.run([sys.executable, str(HERE.parent / "Plot" / "PyConPlot.py"), "-f", str(data), "-o",
                        str(HERE / "jt_stereo_tanks.png"), "--width", "900", "--height", "320", "--cols", "1",
                        "--palette", "tab10", "--legendpos", "upper right"], check=True, stdout=subprocess.DEVNULL)


if __name__ == "__main__":
    main()
