"""Shared signal processing helpers: time-varying filters, noise, smoothing."""

import math

import numpy as np
from scipy import signal

from ._jit import njit

SPEED_OF_SOUND = 343.0  # m/s in air at 20 degrees Celsius

MODE_LOWPASS = 0
MODE_BANDPASS = 1  # normalized: unity gain at the center frequency
MODE_HIGHPASS = 2


@njit
def _svf(x, fc, q, fs, mode):
    # Topology preserving transform state variable filter (Zavalishin,
    # "The Art of VA Filter Design", 2012), safe for per-sample modulation.
    n = x.shape[0]
    y = np.empty(n)
    ic1 = 0.0
    ic2 = 0.0
    k = 1.0 / q
    fmax = 0.49 * fs
    for i in range(n):
        f = fc[i]
        if f > fmax:
            f = fmax
        elif f < 1.0:
            f = 1.0
        g = math.tan(math.pi * f / fs)
        a1 = 1.0 / (1.0 + g * (g + k))
        a2 = g * a1
        a3 = g * a2
        v3 = x[i] - ic2
        v1 = a1 * ic1 + a2 * v3
        v2 = ic2 + a2 * ic1 + a3 * v3
        ic1 = 2.0 * v1 - ic1
        ic2 = 2.0 * v2 - ic2
        if mode == 0:
            y[i] = v2
        elif mode == 1:
            y[i] = k * v1
        else:
            y[i] = x[i] - k * v1 - v2
    return y


def svf(x, fc, q, fs, mode):
    """Run a state variable filter with per-sample cutoff ``fc`` (array or scalar)."""
    x = np.ascontiguousarray(x, dtype=np.float64)
    fc = np.broadcast_to(np.asarray(fc, dtype=np.float64), x.shape).copy()
    return _svf(x, fc, float(q), float(fs), int(mode))


def bandpass_noise(n, rng, center_hz, bandwidth_oct, fs):
    """White noise band-limited around ``center_hz``, normalized to unit RMS."""
    if n <= 0:
        return np.zeros(0)
    white = rng.standard_normal(n + 512)
    lo = center_hz * 2.0 ** (-bandwidth_oct / 2.0)
    hi = center_hz * 2.0 ** (bandwidth_oct / 2.0)
    nyq = 0.5 * fs
    lo = max(lo, 5.0)
    hi = min(hi, 0.9 * nyq)
    if hi <= lo * 1.05:
        hi = min(lo * 1.5, 0.95 * nyq)
    sos = signal.butter(2, [lo / nyq, hi / nyq], btype="bandpass", output="sos")
    y = signal.sosfilt(sos, white)[512:]
    rms = np.sqrt(np.mean(y * y))
    return y / rms if rms > 0 else y


def lowpass_noise(n, rng, cutoff_hz, fs):
    """White noise low-passed at ``cutoff_hz``, normalized to unit RMS."""
    if n <= 0:
        return np.zeros(0)
    white = rng.standard_normal(n + 256)
    cutoff = min(max(cutoff_hz, 1.0), 0.45 * fs)
    sos = signal.butter(2, cutoff / (0.5 * fs), output="sos")
    y = signal.sosfilt(sos, white)[256:]
    rms = np.sqrt(np.mean(y * y))
    return y / rms if rms > 0 else y


def smooth(x, time_s, fs):
    """Zero-phase one-pole smoothing with time constant ``time_s``."""
    if time_s <= 0 or len(x) < 4:
        return np.asarray(x, dtype=np.float64)
    a = math.exp(-1.0 / (time_s * fs))
    return signal.filtfilt([1.0 - a], [1.0, -a], x, padlen=min(len(x) - 1, 64))


def dc_block(x, cutoff_hz, fs):
    """First order high-pass to remove offsets and very slow drift."""
    if len(x) == 0:
        return x
    cutoff = min(max(cutoff_hz, 1.0), 0.45 * fs)
    b, a = signal.butter(1, cutoff / (0.5 * fs), btype="highpass")
    return signal.lfilter(b, a, x)


def smoothstep(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3.0 - 2.0 * x)


def effort_level(effort):
    """Radiated amplitude for an effort value.

    Proportional to effort (sound pressure follows airflow), faded to zero
    below 0.2, where the syrinx oscillation starts or stops. On the saddle-node
    side the oscillation appears with full amplitude, so without this fade
    every onset and offset would click.
    """
    e = np.clip(np.asarray(effort, dtype=np.float64), 0.0, 1.5)
    return e * smoothstep((e - 0.2) / 0.55)
