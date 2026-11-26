"""Compare the C++ syrinx waveforms (SyrinxExplore) with the Python reference.

Usage: python compare_waveforms.py DATA_DIR OUT.png

For each syrinx_wave_<source>_<tonality>.txt in DATA_DIR the same constant control (1 kHz,
effort 1, 192 kHz, no roughness) is rendered with the Python syrinx. Prints the largest
difference and the f0 of both; plots the last 4 ms of both.
"""

import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
from birdsynth import analysis  # noqa: E402
from birdsynth.sources import syrinx  # noqa: E402

FS = 192000
F0 = 1000.0


def python_render(source, tonality, n):
    voice = {"f0": np.full(n, F0), "effort": np.ones(n), "tonality": np.full(n, tonality)}
    return syrinx.render([voice], 0.0, FS, np.random.default_rng(0), source=source)[0]


def f0_of(y):
    _, track = analysis.pitch_track(y[int(0.05 * FS) :], FS, F0 / 1.6, F0 * 1.6)
    return float(np.nanmedian(track))


def main(argv):
    data, out = Path(argv[1]), argv[2]
    files = sorted(data.glob("syrinx_wave_*.txt"))
    fig, axes = plt.subplots(len(files), 1, figsize=(12, 2.0 * len(files)), dpi=120, squeeze=False)
    for ax, path in zip(axes[:, 0], files, strict=True):
        _, _, source, tonality = path.stem.split("_")
        cpp = np.loadtxt(path)
        ref = python_render(source, float(tonality), len(cpp))
        diff = float(np.max(np.abs(cpp - ref)))
        print(
            f"{source:8s} tonality {tonality}: largest difference {diff:.2e} of peak "
            f"{np.max(np.abs(ref)):.3f}, f0 C++ {f0_of(cpp):.2f} Hz, Python {f0_of(ref):.2f} Hz"
        )
        n = int(0.004 * FS)
        t = np.arange(n) / FS * 1000.0
        ax.plot(t, ref[-n:], lw=2.5, color="#bbbbbb", label="Python reference")
        ax.plot(t, cpp[-n:], lw=0.9, color="#c0392b", label="C++ SyrinxOscillator")
        ax.set_title(f"{source}, tonality {tonality}: largest difference {diff:.1e}", fontsize=9)
        ax.grid(alpha=0.3)
    axes[0, 0].legend(fontsize=8, loc="upper right")
    axes[-1, 0].set_xlabel("time (ms), last 4 ms of 100 ms")
    fig.tight_layout()
    fig.savefig(out)
    print(out)


if __name__ == "__main__":
    main(sys.argv)
