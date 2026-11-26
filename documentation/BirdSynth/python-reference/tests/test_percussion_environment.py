import numpy as np
import pytest

from birdsynth import environment, percussion, scaling


def test_clatter_times_count_and_rate(rng):
    t = percussion.hit_times("clatter", 21, None, [10.0, 10.0], 0.0, 1.0, rng)
    assert len(t) == 21
    assert np.allclose(np.diff(t), 0.1)


def test_clatter_duration_override(rng):
    t = percussion.hit_times("clatter", 11, 2.0, [5.0, 20.0], 0.05, 1.0, rng)
    assert t[0] == 0.0 and t[-1] == pytest.approx(2.0)
    assert np.all(np.diff(t) > 0)


def test_single_hit_kinds(rng):
    bird = scaling.resolve_bird({"mass_kg": 0.5})
    for kind in ("clap", "snap", "click"):
        times = percussion.hit_times(kind, 1, None, None, None, 1.0, rng)
        y = percussion.render(bird, kind, 96000, rng, times)
        assert np.all(np.isfinite(y)) and 0 < np.max(np.abs(y)) <= 1.0


# ISO 9613-2:1996 Table 2, 20 degrees Celsius, 70 % relative humidity (dB/km),
# values computed with the ISO 9613-1 formulas.
ISO_20C_70RH = {1000: 4.98, 2000: 9.02, 4000: 22.9, 8000: 76.6}


@pytest.mark.parametrize("freq,db_per_km", sorted(ISO_20C_70RH.items()))
def test_iso9613_absorption(freq, db_per_km):
    value = environment.absorption_db_per_m(freq, 20.0, 70.0) * 1000.0
    assert value == pytest.approx(db_per_km, rel=0.03)


def test_absorption_removes_highs():
    fs = 48000
    x = np.random.default_rng(0).standard_normal(fs)
    y = environment.apply_absorption(x, 500.0, fs)
    spec_x = np.abs(np.fft.rfft(x))
    spec_y = np.abs(np.fft.rfft(y))
    f = np.fft.rfftfreq(fs, 1.0 / fs)
    lo = (f > 400) & (f < 600)
    hi = (f > 9000) & (f < 11000)
    expected_lo = 10 ** (-environment.absorption_db_per_m(500.0) * 500.0 / 20.0)
    assert np.median(spec_y[lo] / spec_x[lo]) == pytest.approx(expected_lo, rel=0.03)
    assert np.mean(spec_y[hi] / spec_x[hi]) < 0.01


def test_reverb_and_stereo(rng):
    x = np.zeros(48000)
    x[100] = 1.0
    y = environment.apply(
        x, {"reverb": "forest", "mix": 0.5, "channels": 2, "pan": 0.5}, 48000, rng
    )
    assert y.ndim == 2 and y.shape[1] == 2 and y.shape[0] > len(x)
    assert np.sum(y[:, 1] ** 2) > np.sum(y[:, 0] ** 2)
