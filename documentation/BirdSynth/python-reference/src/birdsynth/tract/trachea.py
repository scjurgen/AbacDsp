"""Trachea as a lossy tube, closed at the syrinx and open at the larynx.

Following the tube model used by Perl et al. (2011), Phys. Rev. E 84, 051909:

    p_i(t) = s(t) - r * p_i(t - T),   T = 2L / c

with ``r`` the reflection at the open end and a one-pole low-pass in the
feedback path for wall and radiation losses. The resonances lie at
(2n - 1) c / (4L). The fractional part of the round trip delay is realized
by linear interpolation.
"""

import math

import numpy as np
from scipy import signal

from .._jit import HAVE_NUMBA, njit
from ..dsp import SPEED_OF_SOUND


def _delay_params(length_m, loss_hz, fs):
    p = math.exp(-2.0 * math.pi * min(loss_hz, 0.45 * fs) / fs)
    # The loss low-pass delays by p / (1 - p) samples at low frequencies; take
    # it out of the delay line so the loop delay stays 2L / c.
    delay = 2.0 * length_m / SPEED_OF_SOUND * fs - p / (1.0 - p)
    delay = max(delay, 1.0)
    d = int(math.floor(delay))
    frac = delay - d
    return d, frac, p


def coefficients(length_m, reflection, loss_hz, fs):
    """IIR coefficients of the tube (used as fallback and in tests)."""
    d, frac, p = _delay_params(length_m, loss_hz, fs)
    # H(z) = 1 / (1 + r LP(z) D(z)),  LP(z) = (1 - p) / (1 - p z^-1),
    # D(z) = (1 - frac) z^-d + frac z^-(d+1). Multiplied through by (1 - p z^-1).
    b = np.array([1.0, -p])
    a = np.zeros(d + 2)
    a[0] = 1.0
    a[1] += -p
    a[d] += reflection * (1.0 - p) * (1.0 - frac)
    a[d + 1] += reflection * (1.0 - p) * frac
    return b, a


@njit
def _tube(x, d, frac, p, r):
    n = x.shape[0]
    size = d + 2
    buf = np.zeros(size)
    y = np.empty(n)
    w = 0
    lp = 0.0
    for i in range(n):
        i0 = w - d
        if i0 < 0:
            i0 += size
        i1 = i0 - 1
        if i1 < 0:
            i1 += size
        delayed = (1.0 - frac) * buf[i0] + frac * buf[i1]
        lp = (1.0 - p) * delayed + p * lp
        out = x[i] - r * lp
        buf[w] = out
        y[i] = out
        w += 1
        if w == size:
            w = 0
    return y


def process(x, length_m, reflection, loss_hz, fs):
    x = np.ascontiguousarray(x, dtype=np.float64)
    if reflection <= 0.0 or length_m <= 0.0:
        return x
    # The transmitted part loses about half the reflected energy; this keeps
    # the overall gain close to 1 for typical reflections.
    gain = 1.0 - 0.5 * reflection
    if HAVE_NUMBA:
        d, frac, p = _delay_params(length_m, loss_hz, fs)
        return gain * _tube(x, d, frac, p, float(reflection))
    b, a = coefficients(length_m, reflection, loss_hz, fs)
    return gain * signal.lfilter(b, a, x)


def resonances(length_m, count=4):
    return [(2 * n - 1) * SPEED_OF_SOUND / (4.0 * length_m) for n in range(1, count + 1)]
