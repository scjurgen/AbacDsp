"""Fixed vocal tract resonances (formants) as a parallel resonator bank.

The trachea and the OEC alone give either one broad hump or the regular odd
harmonic series of a tube. Real calls of many larger birds (corvids, geese,
cranes) show a few distinct, fairly narrow resonances with deep valleys
between them, shaped by the whole tract including larynx, mouth and beak
(Fitch 1999; Fletcher, Riede, Suthers 2006, JASA 119, 1005). A parallel bank
of second order peak filters, each with unity gain at its center times its
own gain, reproduces this: the output is the weighted sum of the bands, so
the valleys between formants fall as deep as the bandwidths allow.
"""

import numpy as np
from scipy import signal


def process(x, formants, fs):
    """Filter ``x`` through ``formants``, a list of ``(hz, q, gain_db)``.

    Formants at or above 0.45 fs are skipped. Returns ``x`` unchanged when
    the list is empty.
    """
    if not formants:
        return x
    y = np.zeros(len(x))
    used = 0
    for hz, q, gain_db in formants:
        if hz >= 0.45 * fs:
            continue
        b, a = signal.iirpeak(hz, q, fs=fs)
        y += 10.0 ** (gain_db / 20.0) * signal.lfilter(b, a, x)
        used += 1
    return y if used else x
