"""Oropharyngeal-esophageal cavity (OEC) as a time-varying resonator.

Songbirds expand the OEC so that its resonance follows the fundamental and
suppresses the harmonics (Riede, Suthers, Fletcher, Blevins 2006, PNAS 103,
5543). Doves and owls call with a closed beak through an inflated cavity with
a fixed, low resonance. Modeled as a normalized band-pass (unity gain at the
resonance) mixed with the dry signal.
"""

import numpy as np

from .. import dsp


def process(x, center_hz, q, mix, fs):
    if mix <= 0.0:
        return np.asarray(x, dtype=np.float64)
    bp = dsp.svf(x, center_hz, q, fs, dsp.MODE_BANDPASS)
    return (1.0 - mix) * x + mix * bp
