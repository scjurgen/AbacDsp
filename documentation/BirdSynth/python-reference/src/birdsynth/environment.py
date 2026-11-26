"""Propagation and space: distance, atmospheric absorption, reverb, panning.

Atmospheric absorption follows ISO 9613-1:1993 (pure tone attenuation
coefficient as a function of frequency, temperature, humidity and pressure).
The reverb convolves with a synthetic impulse response: a few early
reflections plus exponentially decaying noise whose decay time differs per
band (high frequencies die out faster, stronger in vegetation).
"""

import numpy as np
from scipy import signal

REVERB_PRESETS = {
    # name: (rt60 low, rt60 mid, rt60 high in s, predelay s, early reflection count)
    "none": None,
    "open": (0.25, 0.2, 0.1, 0.004, 2),
    "forest": (1.4, 1.1, 0.5, 0.012, 6),
    "reed_bed": (0.6, 0.45, 0.2, 0.006, 4),
    "cave": (3.0, 2.6, 1.6, 0.025, 8),
}


def absorption_db_per_m(freq_hz, temperature_c=20.0, humidity_pct=70.0, pressure_kpa=101.325):
    """ISO 9613-1 atmospheric absorption coefficient in dB per meter."""
    f = np.asarray(freq_hz, dtype=np.float64)
    t = temperature_c + 273.15
    t0 = 293.15
    t01 = 273.16
    pa = pressure_kpa / 101.325
    c = -6.8346 * (t01 / t) ** 1.261 + 4.6151
    h = humidity_pct * 10.0**c / pa
    fr_o = pa * (24.0 + 4.04e4 * h * (0.02 + h) / (0.391 + h))
    fr_n = (
        pa
        * (t / t0) ** -0.5
        * (9.0 + 280.0 * h * np.exp(-4.170 * ((t / t0) ** (-1.0 / 3.0) - 1.0)))
    )
    return (
        8.686
        * f**2
        * (
            1.84e-11 / pa * (t / t0) ** 0.5
            + (t / t0) ** -2.5
            * (
                0.01275 * np.exp(-2239.1 / t) / (fr_o + f**2 / fr_o)
                + 0.1068 * np.exp(-3352.0 / t) / (fr_n + f**2 / fr_n)
            )
        )
    )


def apply_absorption(x, distance_m, fs, temperature_c=20.0, humidity_pct=70.0):
    """Zero phase spectral attenuation of ``x`` (axis 0) over ``distance_m``."""
    if distance_m <= 0:
        return x
    n = x.shape[0]
    nfft = 1 << int(np.ceil(np.log2(max(n, 2))))
    freqs = np.fft.rfftfreq(nfft, 1.0 / fs)
    gain = 10.0 ** (-absorption_db_per_m(freqs, temperature_c, humidity_pct) * distance_m / 20.0)
    spec = np.fft.rfft(x, nfft, axis=0)
    shape = (-1,) + (1,) * (x.ndim - 1)
    return np.fft.irfft(spec * gain.reshape(shape), nfft, axis=0)[:n]


def impulse_response(preset, fs, rng):
    params = REVERB_PRESETS[preset]
    if params is None:
        return None
    rt_low, rt_mid, rt_high, predelay, n_early = params
    length = int((max(rt_low, rt_mid, rt_high) * 1.1 + predelay) * fs)
    t = np.arange(length) / fs
    nyq = 0.5 * fs
    bands = [
        (signal.butter(2, 300.0 / nyq, output="sos"), rt_low),
        (signal.butter(2, [300.0 / nyq, 3000.0 / nyq], btype="bandpass", output="sos"), rt_mid),
        (signal.butter(2, 3000.0 / nyq, btype="highpass", output="sos"), rt_high),
    ]
    tail = np.zeros(length)
    for sos, rt in bands:
        noise = signal.sosfilt(sos, rng.standard_normal(length))
        tail += noise * np.exp(-6.9078 * t / rt)
    onset = np.clip((t - predelay) / 0.01, 0.0, 1.0)
    tail *= onset
    for _ in range(n_early):
        i = int((predelay + rng.uniform(0.0, 0.05)) * fs)
        if i < length:
            tail[i] += rng.uniform(0.3, 0.8) * rng.choice([-1.0, 1.0])
    return tail / np.sqrt(np.sum(tail**2))


def apply(x, spec, fs, rng):
    """Apply the score's ``environment`` block. Returns shape (n,) or (n, 2)."""
    if not spec:
        return x
    channels = int(spec.get("channels", 1))
    distance = float(spec.get("distance_m", 0.0))
    if distance > 0:
        x = apply_absorption(
            x,
            distance,
            fs,
            float(spec.get("temperature_c", 20.0)),
            float(spec.get("humidity_pct", 70.0)),
        )
    if channels == 2:
        pan = float(spec.get("pan", 0.0))
        angle = (pan + 1.0) * np.pi / 4.0
        x = np.stack([np.cos(angle) * x, np.sin(angle) * x], axis=1)
    preset = spec.get("reverb", "none")
    mix = float(spec.get("mix", 0.25))
    if preset != "none" and mix > 0:
        if x.ndim == 1:
            ir = impulse_response(preset, fs, rng)
            wet = signal.fftconvolve(x, ir)
            x = np.concatenate([x, np.zeros(len(wet) - len(x))])
            x = (1.0 - mix) * x + mix * wet
        else:
            irs = [impulse_response(preset, fs, rng) for _ in range(2)]
            wet = np.stack([signal.fftconvolve(x[:, c], irs[c]) for c in range(2)], axis=1)
            x = np.concatenate([x, np.zeros((len(wet) - len(x), 2))])
            x = (1.0 - mix) * x + mix * wet
    return x
