"""Parametric tonal source: band-limited additive synthesis.

Phase is integrated per sample from the instantaneous frequency, so fast
sweeps and trills keep exact phase continuity. Tonality sets the harmonic
roll-off (1: pure sine, 0: bright, slowly decaying harmonic series).
"""

import numpy as np

from .. import dsp

MAX_HARMONICS = 40


def render(f0, effort, tonality, fs, rng, jitter=0.0, shimmer=0.0):
    f0 = np.asarray(f0, dtype=np.float64)
    n = len(f0)
    t = np.clip(np.asarray(tonality, dtype=np.float64), 0.0, 1.0)
    e = np.clip(np.asarray(effort, dtype=np.float64), 0.0, 1.5)
    if jitter > 0.0:
        cutoff = max(20.0, 0.05 * float(np.median(f0)))
        f0 = f0 * (1.0 + 0.02 * jitter * dsp.lowpass_noise(n, rng, cutoff, fs))
    phase = 2.0 * np.pi * np.cumsum(f0) / fs
    ratio = 0.03 + 0.8 * (1.0 - t) * (0.6 + 0.4 * np.minimum(e, 1.0))
    out = np.zeros(n)
    norm = np.zeros(n)
    amp = np.ones(n)
    nyq_limit = 0.45 * fs
    for k in range(1, MAX_HARMONICS + 1):
        mask = (k * f0) < nyq_limit
        if not mask.any():
            break
        out += amp * mask * np.sin(k * phase)
        norm += amp
        amp = amp * ratio
        if np.all(amp < 1e-4):
            break
    out /= np.maximum(norm, 1e-9)
    level = dsp.effort_level(e)
    if shimmer > 0.0:
        level = level * (1.0 + 0.1 * shimmer * dsp.lowpass_noise(n, rng, 40.0, fs))
    return 0.5 * out * level
