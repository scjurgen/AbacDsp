"""Beak: gape dependent low-pass plus radiation high-pass.

A wider gape raises the cutoff frequency of the beak (Hoese et al. 2000,
J. Exp. Biol. 203, 1845; Nelson, Beckers, Suthers 2005, J. Exp. Biol. 208,
297). The beak tube resonance ``resonance_hz`` (c / 4l) sets the scale. The
radiation from a small opening rises with about 6 dB per octave below
ka = 1; ``radiation`` mixes in this first order high-pass.
"""

import numpy as np

from .. import dsp
from ..dsp import SPEED_OF_SOUND


def cutoff(gape, resonance_hz):
    # Closed beak: about a third of the beak resonance; wide open: several
    # times above it, since an open bill radiates almost unfiltered.
    g = np.clip(gape, 0.0, 1.0)
    return resonance_hz * (0.3 + 3.0 * g**1.5)


def process(x, gape, resonance_hz, radiation, opening_radius_m, fs):
    fc = cutoff(np.asarray(gape, dtype=np.float64), resonance_hz)
    y = dsp.svf(x, fc, 0.9, fs, dsp.MODE_LOWPASS)
    if radiation > 0.0:
        f_rad = SPEED_OF_SOUND / (2.0 * np.pi * max(opening_radius_m, 1e-4))
        hp = dsp.svf(y, np.full(len(y), f_rad), 0.5, fs, dsp.MODE_HIGHPASS)
        y = (1.0 - radiation) * y + radiation * hp * 2.0
    return y
