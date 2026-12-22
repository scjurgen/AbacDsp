#!/usr/bin/env python3
"""Renders one figure per data file of ApproximationsExplore: overlay, delta and cost box."""

import argparse
import pathlib

import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt
import numpy as np


FLOOR_EXPONENT = -8


def signed_log(delta):
    magnitude = np.maximum(np.abs(delta), 10.0 ** FLOOR_EXPONENT)
    return np.sign(delta) * (np.log10(magnitude) - FLOOR_EXPONENT)


def set_signed_log_ticks(axis):
    decades = -FLOOR_EXPONENT
    labelled = range(-decades, decades + 1, 2)
    labels = [f"{'+' if k > 0 else '-'}$10^{{{abs(k) + FLOOR_EXPONENT}}}$" for k in labelled]
    labels[len(labels) // 2] = rf"$\leq 10^{{{FLOOR_EXPONENT}}}$"
    axis.set_yticks(list(labelled), labels)
    axis.set_yticks(range(-decades + 1, decades, 2), minor=True)
    axis.set_ylim(-decades, decades)


def read_routine(path):
    meta = {}
    with path.open() as stream:
        for line in stream:
            key, _, value = line.rstrip("\n").partition(" ")
            if key == "data":
                break
            meta[key] = value
        columns = np.loadtxt(stream, unpack=True)
    return meta, columns


def cost_text(meta):
    lines = [
        "Cost per call",
        "",
        f"constants       {meta['constants']:>3}",
        f"multiplications {meta['multiplications']:>3}",
        f"additions       {meta['additions']:>3}",
    ]
    if meta["other"]:
        lines += ["", "also:"] + [f"  {item}" for item in meta["other"].split(";")]
    if meta["name"].startswith("fastSinCos"):
        lines += ["", "cost of sine and", "cosine together"]
    return "\n".join(lines)


def set_pi_ticks(axis, half_range):
    quarter = np.pi / 4.0
    steps = int(round(half_range / quarter))
    labels = {0: "0", 1: r"$\pi/4$", 2: r"$\pi/2$", 3: r"$3\pi/4$", 4: r"$\pi$"}
    ticks = range(-steps, steps + 1)
    axis.set_xticks([k * quarter for k in ticks])
    axis.set_xticklabels([("-" if k < 0 else "") + labels[abs(k)] for k in ticks])


def render(meta, columns, outfile):
    x, reference, approximation, delta = columns
    function = meta["function"]
    scale = float(meta["scale"])
    unit_input = scale != 1.0
    angle = r"\pi/2" if scale < 2.0 else r"\pi"
    label = meta["name"].removesuffix("_pm1") + (r" ($\pm 1$)" if unit_input else "")
    ideal = rf"std::{function}($x\,{angle}$)" if unit_input else f"std::{function}"
    figure, (overlay, error) = plt.subplots(2, 1, figsize=(13, 10), sharex=True)
    figure.subplots_adjust(left=0.08, right=0.74, top=0.95, bottom=0.07, hspace=0.12)

    overlay.plot(x, reference, color="0.72", linewidth=5.0, label=ideal)
    overlay.plot(x, approximation, color="C3", linewidth=1.3, linestyle="--", label=label)
    overlay.plot(x, delta, color="C0", linewidth=1.3, label="delta")
    overlay.set_title(f"{label} against {ideal}")
    overlay.set_ylabel("value")
    overlay.legend(loc="best")

    error.plot(x, signed_log(delta), color="C0", linewidth=0.8)
    error.axhline(0.0, color="0.4", linewidth=0.8)
    error.set_title(f"delta, max |error| = {meta['maxerror']}")
    error.set_ylabel(f"{label} - {ideal}")
    set_signed_log_ticks(error)

    overlay.grid(True, alpha=0.6)
    error.grid(True, which="both", alpha=0.6)
    if unit_input:
        error.set_xticks(np.linspace(-1.0, 1.0, 9))
        error.set_xlabel(rf"x ($\pm 1$ stands for $\pm {angle}$)")
    else:
        set_pi_ticks(error, float(meta["halfrange"]))
        error.set_xlabel("x (radians)")
    error.set_xlim(x[0], x[-1])

    figure.text(0.765, 0.95,cost_text(meta), va="top", ha="left", family="monospace", fontsize=11,
                bbox={"boxstyle": "round,pad=0.8", "facecolor": "white", "edgecolor": "0.5"})
    figure.savefig(outfile, dpi=130)
    plt.close(figure)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("datadir", type=pathlib.Path)
    parser.add_argument("outdir", type=pathlib.Path)
    args = parser.parse_args()
    for path in sorted(args.datadir.glob("*.txt")):
        meta, columns = read_routine(path)
        render(meta, columns, args.outdir / f"sc_{meta['name']}.png")


if __name__ == "__main__":
    main()
