#!/usr/bin/env python3
"""Plots the left and right speaker of each JaysTwin cabinet against the fit: the peaks and notches move by
frequencySpread in frequency and are scaled by depthSpread in depth (per cabinet), in opposite directions per
side; the level of each side is trimmed to the fit's 500 Hz to 2 kHz level (src/includes/Filters/TwinCabinet.h,
read from there).

Usage: cabinet_sides.py [--rate 48000] [--chart]
Prints the left to right difference per cabinet (rms and worst over 35 Hz to 8 kHz, the mean of both sides against
the fit) and writes generated/jt_cabinet_sides.txt; with --chart renders jt_cabinet_sides.png next to this script
(documentation/Plot/PyConPlot.py). numpy only.
"""
import argparse
import pathlib
import re
import subprocess
import sys

import numpy as np

from fit_cabinet import KINDS, response_db

HERE = pathlib.Path(__file__).resolve().parent
HEADER = HERE.parents[1] / "src" / "includes" / "Filters" / "TwinCabinet.h"


def read_tables(text):
    tables = {}
    for name, key in (("kTwinJensen", "jensen"), ("kTwinBludotone", "bludotone")):
        block = text[text.index(f"inline constexpr TwinCabinetFit {name}"):]
        rows = re.findall(r"BiquadFilterType::(\w+), ([0-9.]+)f, ([0-9.]+)f, (-?[0-9.]+)f", block)[:len(KINDS)]
        spread = re.search(r"\}\},\s*(-?[0-9.]+)f, ([0-9.]+)f, ([0-9.]+)f\};", block)
        tables[key] = ([(float(f), float(q), float(g)) for _, f, q, g in rows],
                       float(spread.group(2)), float(spread.group(3)))
    return tables


def side(params, direction, spread_f, spread_d):
    out = []
    for kind, (f, q, g) in zip(KINDS, params):
        if kind == "Peak":
            f, g = f * (1 + direction * spread_f), g * (1 - direction * spread_d)
        out.append((f, q, g))
    return out


PASSBAND = 500.0 * 2.0 ** (2.0 * np.arange(13) / 12.0)


def trimmed(params, direction, centre_params, spread_f, spread_d, rate):
    """The side's response, trimmed to the centre's mean level from 500 Hz to 2 kHz as TwinCabinet.h does."""
    moved = side(params, direction, spread_f, spread_d)
    offset = np.mean(response_db(moved, PASSBAND, rate)) - np.mean(response_db(centre_params, PASSBAND, rate))
    return lambda freqs: response_db(moved, freqs, rate) - offset


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--rate", type=float, default=48000.0)
    parser.add_argument("--chart", action="store_true")
    args = parser.parse_args()
    text = HEADER.read_text()
    freqs = 35.0 * (16000.0 / 35.0) ** (np.arange(2400) / 2399.0)
    inside = freqs <= 8000.0
    plot = []
    for name, (params, spread_f, spread_d) in read_tables(text).items():
        centre = response_db(params, freqs, args.rate)
        left = trimmed(params, -1, params, spread_f, spread_d, args.rate)(freqs)
        right = trimmed(params, +1, params, spread_f, spread_d, args.rate)(freqs)
        diff = left - right
        print(f"{name}: left - right rms {np.sqrt(np.mean(diff[inside] ** 2)):.2f} dB, "
              f"worst {np.max(np.abs(diff[inside])):.2f} dB, mean of sides vs fit worst "
              f"{np.max(np.abs(0.5 * (left + right) - centre)[inside]):.2f} dB")
        plot.append(f'@New plot: title="{name}: left and right speaker against the fit" labelx="frequency (Hz)" '
                    'labely="dB" logx=true hzticks=true miny=-40 maxy=15')
        for label, curve in (("fit", centre), ("left", left), ("right", right)):
            plot.append(f"#{label}")
            plot += [f"{f:g} {v:.3f}" for f, v in zip(freqs, curve)]
        plot.append(f'@New plot: title="{name}: left minus right" labelx="frequency (Hz)" labely="dB" logx=true '
                    'hzticks=true miny=-4 maxy=4')
        plot.append("#left - right")
        plot += [f"{f:g} {v:.3f}" for f, v in zip(freqs, diff)]
    data = HERE / "generated" / "jt_cabinet_sides.txt"
    data.parent.mkdir(exist_ok=True)
    data.write_text("\n".join(plot) + "\n", encoding="ascii")
    if args.chart:
        subprocess.run([sys.executable, str(HERE.parent / "Plot" / "PyConPlot.py"), "-f", str(data), "-o",
                        str(HERE / "jt_cabinet_sides.png"), "--width", "900", "--height", "300", "--cols", "1",
                        "--palette", "tab10", "--legendpos", "lower center"], check=True, stdout=subprocess.DEVNULL)


if __name__ == "__main__":
    main()
