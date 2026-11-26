"""Compare the C++ tract impulse responses (TractExplore) with the Python reference.

Usage: python compare_tract.py DATA_DIR OUT.png

Renders the same pieces with the crow-caw bird in Python, plots both magnitude responses and
prints the largest difference in dB from 100 Hz to 20 kHz where the response is above -60 dB.
The eq is compared with its curve (Python applies it as a zero-phase filter), the air
absorption with ISO 9613-1 from 500 Hz to 20 kHz, where below -40 dB only a missing
attenuation counts (the criterion of its fit).
"""

import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
from birdsynth import environment, load_preset, scaling  # noqa: E402
from birdsynth.tract import beak, eq, formants, oec, trachea  # noqa: E402

TRACT_RATE = 192000
N = 1 << 16
FREQS = np.geomspace(100.0, 20000.0, 400)


def magnitude_db(h, fs):
    spectrum = np.fft.rfft(h, 1 << 20)
    bins = np.fft.rfftfreq(1 << 20, 1.0 / fs)
    return 20.0 * np.log10(np.maximum(np.interp(FREQS, bins, np.abs(spectrum)), 1e-12))


def python_responses(bird):
    imp = np.zeros(N)
    imp[0] = 1.0
    fs = TRACT_RATE
    f0 = bird.base_frequency_hz
    gape = np.full(N, bird.gape)
    radius = 0.15 * bird.beak_length_m
    chain = trachea.process(imp, bird.trachea_length_m, 0.1, bird.trachea_loss_hz, fs)
    chain = oec.process(chain, np.full(N, f0), bird.oec_q, bird.oec_mix, fs)
    chain = formants.process(chain, bird.formants, fs)
    chain = beak.process(chain, gape, bird.beak_resonance_hz, bird.radiation, radius, fs)
    return {
        "trachea": trachea.process(imp, bird.trachea_length_m, 0.9, bird.trachea_loss_hz, fs),
        "oec": oec.process(imp, np.full(N, f0), bird.oec_q, 0.7, fs),
        "formants": formants.process(imp, bird.formants, fs),
        "beak": beak.process(imp, gape, bird.beak_resonance_hz, bird.radiation, radius, fs),
        "chain": chain,
    }


def main(argv):
    data, out = Path(argv[1]), argv[2]
    bird = scaling.resolve_bird(load_preset("crow-caw")["bird"])
    reference = {k: magnitude_db(v, TRACT_RATE) for k, v in python_responses(bird).items()}
    reference["eq"] = 20.0 * np.log10(eq.gain_curve(FREQS, bird.eq))
    for d in (10, 50, 100, 200):
        reference[f"air{d}"] = -environment.absorption_db_per_m(FREQS) * d
    names = ["trachea", "oec", "formants", "beak", "chain", "eq", "air10", "air50", "air100"]
    names.append("air200")
    titles = {
        "trachea": "trachea, reflection 0.9",
        "oec": "OEC at the base frequency, mix 0.7",
        "formants": "formant bank",
        "beak": "beak, gape 1, radiation 1",
        "chain": "whole tract of the crow",
        "eq": "eq FIR at 48 kHz against its curve",
    }
    fig, axes = plt.subplots(5, 2, figsize=(14, 16), dpi=110)
    for ax, name in zip(axes.flat, names, strict=True):
        path = next(data.glob(f"tract_{name}_*.txt"))
        fs = float(path.stem.rsplit("_", 1)[1])
        cpp = magnitude_db(np.loadtxt(path), fs)
        ref = reference[name]
        if name.startswith("air"):
            band = FREQS >= 500.0
            error = np.where(ref < -40.0, np.maximum(cpp + 40.0, 0.0), np.abs(cpp - ref))
            diff = float(np.max(error[band]))
        else:
            diff = float(np.max(np.abs(cpp - ref)[ref > -60.0]))
        title = titles.get(name, f"air absorption at {name[3:]} m against ISO 9613-1")
        print(f"{name:9s} largest difference {diff:.2f} dB")
        ax.semilogx(FREQS, ref, lw=2.5, color="#bbbbbb", label="Python / theory")
        ax.semilogx(FREQS, cpp, lw=0.9, color="#c0392b", label="C++")
        ax.set_title(f"{title}: largest difference {diff:.2f} dB", fontsize=9)
        ax.grid(alpha=0.3, which="both")
        ax.set_ylabel("dB")
    axes[0, 0].legend(fontsize=8)
    for ax in axes[-1]:
        ax.set_xlabel("Hz")
    fig.tight_layout()
    fig.savefig(out)
    print(out)


if __name__ == "__main__":
    main(sys.argv)
