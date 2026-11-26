"""Syrinx source: the labial oscillator normal form with time-warped pitch control.

The model is the normal form of Gardner, Cecchi, Magnasco, Laje and Mindlin
(2001), "Simple motor gestures for birdsongs", Phys. Rev. Lett. 87, 208101:

    dx/dt = y
    dy/dt = -αγ² - βγ²x - γ²x³ - γx²y + γ²x² - γxy

With τ = γt it becomes parameter free in time:

    x' = v,    v' = F(x, v) = -α - βx + x² - x³ - x²v - xv

α (air sac pressure) and β (labial tension) select the dynamics: for β > ~0.15
sound starts through a Hopf bifurcation at α ≈ 0 (small, almost sinusoidal
oscillations), for smaller β through a saddle-node on the invariant circle
(pulse-like, harmonic-rich, low natural frequency).

Phenomenological control used here:

- tonality T in [0, 1] moves β along BETA_LOW..BETA_HIGH (T = 1: Hopf side,
  pure whistle; T = 0: saddle-node side, harsh and pulsed),
- effort e moves α from below the onset threshold (silent) to MARGIN above it,
  so the onset, the growth of the oscillation and its timbre come from the
  dynamics,
- pitch is imposed by warping time: γ(t) = f0(t) / f_cal(T, e), where f_cal is
  the natural frequency (cycles per unit τ) taken from a calibration table.

Two voices (left and right syrinx halves, Suthers 1990) are integrated
together and can be coupled diffusively, which yields biphonation and, with
pressure noise ("roughness"), irregular and chaotic vocalizations.
"""

import argparse
import json
import math
from functools import lru_cache
from pathlib import Path

import numpy as np

from .. import dsp
from .._jit import njit

BETA_LOW = -0.4
BETA_HIGH = 0.6
EFFORT_ON = 0.2  # effort at which the oscillation sets in
MARGIN = 0.045  # α above the onset threshold at effort 1
BELOW = 0.1  # α below the onset threshold at effort 0
EFFORT_MAX = 1.5
MIN_FREQ_FRACTION = 0.35  # clamp of f_cal near the saddle-node (avoids huge warps)
ROUGHNESS_SCALE = 0.06  # std of α noise at roughness 1
H_TAU_MAX = 0.04  # largest RK4 step in τ units during synthesis

TONALITY_GRID = np.linspace(0.0, 1.0, 21)
EFFORT_GRID = np.linspace(0.0, EFFORT_MAX, 16)
CALIBRATION_FILE = Path(__file__).with_name("syrinx_calibration.json")


@njit
def _force(x, v, a, b):
    return -a - b * x + x * x - x * x * x - x * x * v - x * v


@njit
def _simulate_const(a, b, h, n, x0, v0):
    out = np.empty(n)
    x = x0
    v = v0
    for i in range(n):
        k1x = v
        k1v = _force(x, v, a, b)
        k2x = v + 0.5 * h * k1v
        k2v = _force(x + 0.5 * h * k1x, v + 0.5 * h * k1v, a, b)
        k3x = v + 0.5 * h * k2v
        k3v = _force(x + 0.5 * h * k2x, v + 0.5 * h * k2v, a, b)
        k4x = v + h * k3v
        k4v = _force(x + h * k3x, v + h * k3v, a, b)
        x += h / 6.0 * (k1x + 2.0 * k2x + 2.0 * k3x + k4x)
        v += h / 6.0 * (k1v + 2.0 * k2v + 2.0 * k3v + k4v)
        if abs(x) > 1.0e3:
            out[i:] = np.nan
            return out
        out[i] = x
    return out


@njit
def _deriv(x0, v0, x1, v1, a0, b0, a1, b1, g0, g1, c, d):
    # Diffusive coupling of the oscillating parts only: d = m1 - m0 removes
    # the difference of the mean labial positions, which would otherwise act
    # like a pressure offset and switch the voices on or off.
    k = c * (x1 - x0 - d)
    return g0 * v0, g0 * (_force(x0, v0, a0, b0) + k), g1 * v1, g1 * (_force(x1, v1, a1, b1) - k)


@njit
def _integrate(alpha, beta, gamma, mean_diff, coupling, fs, h_tau_max, x_init):
    # Two voices in real time t; each voice runs on its own warped time scale.
    n = alpha.shape[1]
    out = np.zeros((4, n))  # x0, x1, v0, v1 (v = dx/dτ)
    x0 = x_init[0]
    x1 = x_init[1]
    v0 = 0.0
    v1 = 0.0
    dt = 1.0 / fs
    c = coupling
    for i in range(n):
        g0 = gamma[0, i]
        g1 = gamma[1, i]
        gm = g0 if g0 > g1 else g1
        nsub = int(gm * dt / h_tau_max) + 1
        h = dt / nsub
        a0 = alpha[0, i]
        b0 = beta[0, i]
        a1 = alpha[1, i]
        b1 = beta[1, i]
        d = mean_diff[i]
        for _ in range(nsub):
            k1 = _deriv(x0, v0, x1, v1, a0, b0, a1, b1, g0, g1, c, d)
            k2 = _deriv(
                x0 + 0.5 * h * k1[0],
                v0 + 0.5 * h * k1[1],
                x1 + 0.5 * h * k1[2],
                v1 + 0.5 * h * k1[3],
                a0,
                b0,
                a1,
                b1,
                g0,
                g1,
                c,
                d,
            )
            k3 = _deriv(
                x0 + 0.5 * h * k2[0],
                v0 + 0.5 * h * k2[1],
                x1 + 0.5 * h * k2[2],
                v1 + 0.5 * h * k2[3],
                a0,
                b0,
                a1,
                b1,
                g0,
                g1,
                c,
                d,
            )
            k4 = _deriv(
                x0 + h * k3[0],
                v0 + h * k3[1],
                x1 + h * k3[2],
                v1 + h * k3[3],
                a0,
                b0,
                a1,
                b1,
                g0,
                g1,
                c,
                d,
            )
            x0 += h / 6.0 * (k1[0] + 2.0 * k2[0] + 2.0 * k3[0] + k4[0])
            v0 += h / 6.0 * (k1[1] + 2.0 * k2[1] + 2.0 * k3[1] + k4[1])
            x1 += h / 6.0 * (k1[2] + 2.0 * k2[2] + 2.0 * k3[2] + k4[2])
            v1 += h / 6.0 * (k1[3] + 2.0 * k2[3] + 2.0 * k3[3] + k4[3])
        # Guard against numerical blow-up under extreme noise or coupling.
        if not (abs(x0) < 50.0 and abs(v0) < 500.0):
            x0 = x_init[0]
            v0 = 0.0
        if not (abs(x1) < 50.0 and abs(v1) < 500.0):
            x1 = x_init[1]
            v1 = 0.0
        out[0, i] = x0
        out[1, i] = x1
        out[2, i] = v0
        out[3, i] = v1
    return out


def beta_of(tonality):
    return BETA_LOW + (BETA_HIGH - BETA_LOW) * np.asarray(tonality)


def alpha_of(effort, alpha_on):
    """Map effort to α relative to the onset threshold ``alpha_on``."""
    e = np.asarray(effort, dtype=np.float64)
    above = alpha_on - 0.005 + (MARGIN + 0.005) * (e - EFFORT_ON) / (1.0 - EFFORT_ON)
    below = alpha_on - 0.005 - BELOW * (EFFORT_ON - e) / EFFORT_ON
    return np.where(e >= EFFORT_ON, above, below)


# --------------------------------------------------------------------------
# Calibration


def _measure(a, b, h=0.01, t_total=400.0):
    """Natural frequency (cycles per τ), mean, peak-to-peak amplitude of x and
    peak-to-peak amplitude of the velocity v = dx/dτ."""
    n = int(t_total / h)
    x = _simulate_const(float(a), float(b), h, n, 0.01, 0.0)
    if np.isnan(x).any():
        return math.nan, 0.0, 0.0, 0.0
    tail = x[n // 2 :]
    mean = float(tail.mean())
    amp = float(tail.max() - tail.min())
    if amp < 0.02:
        return math.nan, float(tail[-1]), 0.0, 0.0
    vel = np.gradient(tail, h)
    vamp = float(vel.max() - vel.min())
    m = tail - mean
    idx = np.nonzero((m[:-1] < 0.0) & (m[1:] >= 0.0))[0]
    if len(idx) < 3:
        return math.nan, mean, amp, vamp
    frac = -m[idx] / (m[idx + 1] - m[idx])
    crossings = (idx + frac) * h
    period = float(np.mean(np.diff(crossings)))
    return 1.0 / period, mean, amp, vamp


def _onset_alpha(b):
    lo, hi = -0.3, 1.5
    for _ in range(24):
        mid = 0.5 * (lo + hi)
        _, _, amp, _ = _measure(mid, b, t_total=300.0)
        if amp > 0.05:
            hi = mid
        else:
            lo = mid
    return hi


def compute_calibration():
    """Measure the (tonality, effort) table. Takes about a second with numba."""
    alpha_on = np.array([_onset_alpha(float(beta_of(t))) for t in TONALITY_GRID])
    nt, ne = len(TONALITY_GRID), len(EFFORT_GRID)
    freq = np.full((nt, ne), np.nan)
    mean = np.zeros((nt, ne))
    amp = np.zeros((nt, ne))
    vamp = np.zeros((nt, ne))
    for i, t in enumerate(TONALITY_GRID):
        b = float(beta_of(t))
        for j, e in enumerate(EFFORT_GRID):
            a = float(alpha_of(e, alpha_on[i]))
            freq[i, j], mean[i, j], amp[i, j], vamp[i, j] = _measure(a, b)
        # Below the onset there is no frequency; use the first measured one.
        ok = np.nonzero(np.isfinite(freq[i]))[0]
        if len(ok) == 0:
            raise RuntimeError(f"no oscillation found for tonality {t}")
        freq[i, : ok[0]] = freq[i, ok[0]]
    return {
        "model": "gardner2001_normal_form",
        "beta_range": [BETA_LOW, BETA_HIGH],
        "effort_on": EFFORT_ON,
        "margin": MARGIN,
        "below": BELOW,
        "tonality": TONALITY_GRID.round(6).tolist(),
        "effort": EFFORT_GRID.round(6).tolist(),
        "alpha_on": alpha_on.round(6).tolist(),
        "freq": freq.round(6).tolist(),
        "mean": mean.round(6).tolist(),
        "amp": amp.round(6).tolist(),
        "vamp": vamp.round(6).tolist(),
    }


class Calibration:
    def __init__(self, data):
        self.tonality = np.array(data["tonality"])
        self.effort = np.array(data["effort"])
        self.alpha_on_table = np.array(data["alpha_on"])
        self.freq_table = np.array(data["freq"])
        self.mean_table = np.array(data["mean"])
        self.amp_table = np.array(data["amp"])
        self.vamp_table = np.array(data["vamp"])
        j1 = int(np.argmin(np.abs(self.effort - 1.0)))
        self.amp_full = self.amp_table[:, j1]
        self.vamp_full = self.vamp_table[:, j1]
        self.freq_full = self.freq_table[:, j1]

    def _bilinear(self, table, t, e):
        t = np.clip(t, self.tonality[0], self.tonality[-1])
        e = np.clip(e, self.effort[0], self.effort[-1])
        ti = np.clip(np.searchsorted(self.tonality, t) - 1, 0, len(self.tonality) - 2)
        ei = np.clip(np.searchsorted(self.effort, e) - 1, 0, len(self.effort) - 2)
        tw = (t - self.tonality[ti]) / (self.tonality[ti + 1] - self.tonality[ti])
        ew = (e - self.effort[ei]) / (self.effort[ei + 1] - self.effort[ei])
        v00 = table[ti, ei]
        v01 = table[ti, ei + 1]
        v10 = table[ti + 1, ei]
        v11 = table[ti + 1, ei + 1]
        return v00 * (1 - tw) * (1 - ew) + v01 * (1 - tw) * ew + v10 * tw * (1 - ew) + v11 * tw * ew

    def alpha_on(self, t):
        return np.interp(t, self.tonality, self.alpha_on_table)

    def freq(self, t, e):
        return self._bilinear(self.freq_table, t, e)

    def mean(self, t, e):
        return self._bilinear(self.mean_table, t, e)

    def full_amp(self, t):
        return np.interp(t, self.tonality, self.amp_full)

    def full_vamp(self, t):
        return np.interp(t, self.tonality, self.vamp_full)

    def full_freq(self, t):
        return np.interp(t, self.tonality, self.freq_full)


@lru_cache(maxsize=1)
def calibration():
    if CALIBRATION_FILE.exists():
        data = json.loads(CALIBRATION_FILE.read_text())
    else:  # pragma: no cover - the table ships with the package
        data = compute_calibration()
    return Calibration(data)


# --------------------------------------------------------------------------
# Synthesis


SOURCES = ("position", "velocity")


def render(voices, coupling, fs, rng, source="position", roughness_bandwidth=0.5):
    """Render one or two coupled voices.

    ``voices`` is a list (length 1 or 2) of dicts with per-sample arrays
    ``f0`` (Hz), ``effort`` and ``tonality`` and a scalar ``roughness``.
    ``source`` selects the radiated quantity: the labial position x (smooth,
    dark) or the labial velocity dx/dτ (6 dB per octave brighter, sharp
    pulses on the saddle-node side). Velocity is taken in warped time, so its
    spectral balance does not depend on the pitch.
    ``roughness_bandwidth`` is the cutoff of the pressure noise relative to the
    median f0: around 0.5 the noise makes the pitch wander slowly (5 to 15 ms),
    from about 2 upward it acts from one cycle to the next (rasp, density).
    Returns a list of per-voice signals, roughly within +-0.5 at effort 1.
    """
    if source not in SOURCES:
        raise ValueError(f"unknown syrinx source '{source}'")
    cal = calibration()
    nv = len(voices)
    n = len(voices[0]["f0"])
    alpha = np.zeros((2, n))
    beta = np.zeros((2, n))
    gamma = np.zeros((2, n))
    x_init = np.zeros(2)
    tons, effs = [], []
    for k, v in enumerate(voices):
        t = np.clip(np.asarray(v["tonality"], dtype=np.float64), 0.0, 1.0)
        e = np.clip(np.asarray(v["effort"], dtype=np.float64), 0.0, EFFORT_MAX)
        f0 = np.asarray(v["f0"], dtype=np.float64)
        alpha[k] = alpha_of(e, cal.alpha_on(t))
        rough = float(v.get("roughness", 0.0))
        if rough > 0.0:
            cutoff = roughness_bandwidth * float(np.median(f0))
            alpha[k] += rough * ROUGHNESS_SCALE * dsp.lowpass_noise(n, rng, cutoff, fs)
        beta[k] = beta_of(t)
        fcal = np.maximum(cal.freq(t, e), MIN_FREQ_FRACTION * cal.full_freq(t))
        gamma[k] = f0 / fcal
        x_init[k] = float(cal.mean(t[0], e[0]))
        tons.append(t)
        effs.append(e)
    c = float(coupling) if nv > 1 else 0.0
    mean_diff = np.zeros(n)
    if nv > 1:
        mean_diff = cal.mean(tons[1], effs[1]) - cal.mean(tons[0], effs[0])
    raw = _integrate(alpha, beta, gamma, mean_diff, c, float(fs), H_TAU_MAX, x_init)
    outs = []
    for k in range(nv):
        t, e = tons[k], effs[k]
        if source == "velocity":
            y = raw[2 + k] / cal.full_vamp(t)
        else:
            y = (raw[k] - cal.mean(t, e)) / cal.full_amp(t)
        y = dsp.dc_block(y, 0.25 * float(np.min(voices[k]["f0"])), fs)
        outs.append(y * dsp.effort_level(e))
    return outs


def main(argv=None):  # pragma: no cover - maintenance entry point
    parser = argparse.ArgumentParser(description="Syrinx model maintenance")
    parser.add_argument(
        "--calibrate", action="store_true", help="recompute and write the calibration table"
    )
    args = parser.parse_args(argv)
    if args.calibrate:
        data = compute_calibration()
        CALIBRATION_FILE.write_text(json.dumps(data, indent=1) + "\n")
        print(f"wrote {CALIBRATION_FILE}")


if __name__ == "__main__":  # pragma: no cover
    main()
