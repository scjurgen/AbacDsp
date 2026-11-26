"""Vocal tract correction curve (equalizer) per bird.

Some spectral details of real calls cannot be built from a few resonances:
steep edges and deep valleys between formant regions (in carrion crow calls
about 25 dB between 3.2 and 3.8 kHz). ``tract.eq`` describes the missing part
directly as a curve of ``[frequency, dB]`` points, for example measured as
the difference between the mean spectrum of clean reference calls and that
of the unequalized synthesis (as done for the crow preset). It is
descriptive, not a physical model.

The curve is interpolated linearly in dB over log frequency, held constant
outside the given points, and applied as a zero-phase filter in the
frequency domain over the whole signal (offline rendering, so no latency
concerns).
"""

import numpy as np


def gain_curve(freqs, points):
    """Linear gain at ``freqs`` for ``points`` = list of ``(hz, db)``."""
    if not points:
        return np.ones_like(freqs, dtype=np.float64)
    hz = np.array([p[0] for p in points], dtype=np.float64)
    db = np.array([p[1] for p in points], dtype=np.float64)
    lf = np.log10(np.maximum(freqs, hz[0] * 1e-3))
    return 10.0 ** (np.interp(lf, np.log10(hz), db) / 20.0)


def process(x, points, fs):
    """Apply the curve to ``x``. Returns ``x`` unchanged when ``points`` is empty."""
    if not points:
        return x
    n = len(x)
    pad = int(0.1 * fs)
    nfft = 1 << int(np.ceil(np.log2(n + pad)))
    spec = np.fft.rfft(x, nfft)
    freqs = np.fft.rfftfreq(nfft, 1.0 / fs)
    return np.fft.irfft(spec * gain_curve(freqs, points), nfft)[:n]
