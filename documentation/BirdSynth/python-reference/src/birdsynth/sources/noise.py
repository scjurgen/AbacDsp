"""Noise sources: turbulence in voiced sound, hiss and inspiration noise.

All noise is generated as band-limited white noise and shaped later by the
same vocal tract as the voiced sound.
"""

import numpy as np

from .. import dsp

# kind: (center relative to the bird's base frequency, bandwidth in octaves, level)
NOISE_KINDS = {
    "hiss": (2.0, 3.5, 0.5),
    "breath": (0.8, 3.0, 0.08),
    "turbulent": (1.2, 2.0, 0.3),
}


def turbulence(voiced, effort, amount, f_center, fs, rng):
    """Flow-modulated aspiration noise added to the voiced source.

    The noise follows the opening phase of the labia (positive part of the
    normalized oscillation), so it is pulsed at the fundamental.
    """
    n = len(voiced)
    if amount <= 0.0 or n == 0:
        return np.zeros(n)
    noise = dsp.bandpass_noise(n, rng, f_center, 3.0, fs)
    peak = max(float(np.max(np.abs(voiced))), 1e-9)
    flow = 0.3 + 0.7 * np.clip(voiced / peak, 0.0, 1.0)
    level = np.clip(np.asarray(effort, dtype=np.float64), 0.0, 1.5)
    return amount * 0.5 * noise * flow * level


def render(kind, effort, f_base, fs, rng, center=None, bandwidth=None, level=None):
    """Unvoiced noise element of ``kind`` shaped by the effort envelope."""
    c_rel, bw, lvl = NOISE_KINDS[kind]
    center_hz = (center if center is not None else c_rel) * f_base
    bw = bandwidth if bandwidth is not None else bw
    lvl = level if level is not None else lvl
    e = np.clip(np.asarray(effort, dtype=np.float64), 0.0, 1.5)
    noise = dsp.bandpass_noise(len(e), rng, center_hz, bw, fs)
    if kind == "hiss":
        # A little slow amplitude flutter makes a hiss sound less synthetic.
        noise *= 1.0 + 0.15 * dsp.lowpass_noise(len(e), rng, 30.0, fs)
    return 0.5 * lvl * noise * e
