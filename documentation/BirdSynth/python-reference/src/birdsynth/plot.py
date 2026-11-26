"""Spectrogram plots (needs matplotlib, a dev dependency)."""

import numpy as np
from scipy import signal

from . import wavio


def spectrogram_data(x, fs, max_freq=None, window_s=0.008):
    if x.ndim > 1:
        x = x.mean(axis=1)
    nper = max(int(window_s * fs), 64)
    f, t, s = signal.spectrogram(
        x, fs, window="hann", nperseg=nper, noverlap=int(nper * 0.85), mode="magnitude"
    )
    db = 20.0 * np.log10(s + 1e-12)
    db -= db.max()
    if max_freq is not None:
        keep = f <= max_freq
        f, db = f[keep], db[keep]
    return f, t, db


def spectrogram_png(wav_path, png_path, title=None, max_freq=None, ax=None):
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    x, fs = wavio.read(wav_path)
    f, t, db = spectrogram_data(x, fs, max_freq)
    own = ax is None
    if own:
        fig, ax = plt.subplots(figsize=(12, 4.5), dpi=110)
    ax.pcolormesh(t, f / 1000.0, db, vmin=-80, vmax=0, cmap="magma", shading="auto")
    ax.set_xlabel("time (s)")
    ax.set_ylabel("frequency (kHz)")
    ax.set_title(title or str(wav_path))
    if own:
        fig.tight_layout()
        fig.savefig(png_path)
        plt.close(fig)
    return png_path
