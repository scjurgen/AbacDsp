"""Non-vocal beak sounds by modal synthesis.

Each hit is a short contact noise burst plus a few exponentially decaying
modes of the keratin covered mandibles. Mode frequencies scale with the beak
(``Bird.beak_mode_hz``), decay times with the square root of the time scale. Trains
(clatter, rattle) alternate two slightly different mode sets, since upper and
lower mandible and the contact point vary from hit to hit. An optional throat
pouch resonance (``pouch``) colors the clatter as in storks.

Kinds:
    clap     single clap of both mandibles
    snap     sharp, short, high snap (owl-like bill snapping)
    click    tiny tick, also usable inside songs
    clatter  accelerating or decelerating train of claps
    rattle   fast irregular train of clicks
"""

import numpy as np
from scipy import signal

from . import dsp

MODE_RATIOS = np.array([1.0, 1.71, 2.63, 3.89, 5.3])
MODE_LEVELS = np.array([1.0, 0.6, 0.45, 0.3, 0.2])

# kind: (frequency factor, decay in s at time scale 1, contact burst s, level, default count)
KINDS = {
    "clap": (1.0, 0.0035, 0.0006, 1.0, 1),
    "snap": (1.8, 0.0015, 0.0003, 1.0, 1),
    "click": (2.5, 0.0008, 0.0002, 0.35, 1),
    "clatter": (1.0, 0.0018, 0.0012, 1.0, 12),
    "rattle": (2.0, 0.0012, 0.0003, 0.6, 20),
}
CONTACT_LEVEL = 1.6


def _hit(bird, kind, strength, fs, rng, variant):
    freq_factor, decay, burst, level, _ = KINDS[kind]
    # Hard keratin: decay grows only slowly with size.
    ts = np.sqrt(bird.time_scale)
    decay *= ts
    burst *= ts
    n = int((6.0 * decay + burst) * fs) + 1
    t = np.arange(n) / fs
    detune = 1.0 + (0.04 if variant else -0.03) + 0.02 * rng.standard_normal(len(MODE_RATIOS))
    freqs = bird.beak_mode_hz * freq_factor * MODE_RATIOS * detune
    out = np.zeros(n)
    levels = MODE_LEVELS * rng.uniform(0.5, 1.3, len(MODE_LEVELS))
    for f, a in zip(freqs, levels, strict=True):
        if f >= 0.45 * fs:
            continue
        tau = decay / (1.0 + 0.3 * (f / freqs[0] - 1.0))
        phase = rng.uniform(0.0, 2.0 * np.pi)
        out += a * np.exp(-t / tau) * np.sin(2.0 * np.pi * f * t + phase)
    nb = max(int(burst * fs), 2)
    contact = rng.standard_normal(nb) * np.exp(-np.arange(nb) / (0.3 * nb))
    hp = min(0.25 * bird.beak_mode_hz * freq_factor, 0.4 * fs)
    sos = signal.butter(2, hp / (0.5 * fs), btype="highpass", output="sos")
    contact = signal.sosfilt(sos, contact)
    contact /= max(float(np.max(np.abs(contact))), 1e-12)
    out /= max(float(np.max(np.abs(out))), 1e-12)
    out[:nb] += CONTACT_LEVEL * contact
    peak = float(np.max(np.abs(out)))
    if peak > 0:
        out /= peak
    return 0.5 * level * strength * out


def hit_times(kind, count, duration, rate_hz, jitter, time_scale, rng):
    """Onset times (s) of the hits of one beak event."""
    if kind not in ("clatter", "rattle") or count <= 1:
        return np.zeros(1)
    if rate_hz is None:
        rate_hz = [12.0, 12.0] if kind == "clatter" else [30.0, 30.0]
    if isinstance(rate_hz, (int, float)):
        rate_hz = [rate_hz, rate_hz]
    r0, r1 = (float(r) / time_scale for r in rate_hz)
    if kind == "rattle" and jitter is None:
        jitter = 0.3
    jitter = 0.05 if jitter is None else jitter
    times = [0.0]
    for i in range(1, count):
        frac = i / max(count - 1, 1)
        rate = r0 * (r1 / r0) ** frac
        step = 1.0 / rate
        step *= 1.0 + jitter * rng.uniform(-1.0, 1.0)
        times.append(times[-1] + max(step, 0.2 / rate))
    times = np.array(times)
    if duration is not None and times[-1] > 0:
        times *= duration / times[-1]
    return times


def render(bird, kind, fs, rng, times, strength=None, pouch=0.0, envelope=None):
    """Render a beak event with hits at ``times`` (s, see :func:`hit_times`).

    Returns the signal starting at the first hit.
    """
    hits = [_hit(bird, kind, 1.0, fs, rng, i % 2 == 1) for i in range(len(times))]
    total = int(times[-1] * fs) + max(len(h) for h in hits) + 1
    out = np.zeros(total)
    for i, (t0, h) in enumerate(zip(times, hits, strict=True)):
        frac = i / max(len(times) - 1, 1)
        if strength is None:
            s = 1.0
        elif isinstance(strength, (int, float)):
            s = float(strength)
        else:
            s = float(np.interp(frac, np.linspace(0, 1, len(strength)), strength))
        if envelope is not None:
            s *= float(np.interp(frac, envelope[:, 0], envelope[:, 1]))
        s *= 1.0 + 0.15 * rng.uniform(-1.0, 1.0)
        i0 = int(t0 * fs)
        out[i0 : i0 + len(h)] += s * h
    if pouch > 0.0:
        f_pouch = bird.pouch_hz if bird.pouch_hz > 0 else 0.6 * bird.base_frequency_hz
        res = dsp.svf(out, f_pouch, 4.0, fs, dsp.MODE_BANDPASS)
        out = (1.0 - pouch) * out + pouch * 2.5 * res
    return out
