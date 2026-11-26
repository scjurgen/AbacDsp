"""Stacked spectrograms of WAV files.

Usage: python plot_spectrogram.py OUT.png MAX_HZ WAV TITLE [WAV TITLE ...]
"""

import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
from birdsynth import plot, wavio  # noqa: E402


def main(argv):
    out, max_hz = argv[1], float(argv[2])
    panels = list(zip(argv[3::2], argv[4::2], strict=True))
    size = (13, 3.2 * len(panels))
    fig, axes = plt.subplots(len(panels), 1, figsize=size, dpi=120, squeeze=False)
    for ax, (path, title) in zip(axes[:, 0], panels, strict=True):
        x, fs = wavio.read(path)
        f, t, db = plot.spectrogram_data(x, fs, max_freq=max_hz, window_s=0.004)
        image = ax.pcolormesh(t, f / 1000.0, db, vmin=-90, vmax=0, cmap="magma", shading="auto")
        ax.set_title(title, fontsize=10)
        ax.set_ylabel("kHz")
        fig.colorbar(image, ax=ax, label="dB")
    axes[-1, 0].set_xlabel("time (s)")
    fig.tight_layout()
    fig.savefig(out)
    print(out)


if __name__ == "__main__":
    main(sys.argv)
