import numpy as np
import pytest

from birdsynth import analysis
from birdsynth.sources import syrinx

FS = 192000


def _render(f0, tonality, effort=1.0, seconds=0.25, rng=None, source="position"):
    n = int(seconds * FS)
    rng = rng or np.random.default_rng(0)
    voice = {"f0": np.full(n, f0), "effort": np.full(n, effort), "tonality": np.full(n, tonality)}
    return syrinx.render([voice], 0.0, FS, rng, source=source)[0]


@pytest.mark.parametrize("tonality", [0.0, 0.3, 0.6, 1.0])
def test_threshold_silent_below_and_oscillating_above(tonality):
    cal = syrinx.calibration()
    beta = float(syrinx.beta_of(tonality))
    a_on = float(cal.alpha_on(tonality))
    _, _, amp_low, _ = syrinx._measure(float(syrinx.alpha_of(0.1, a_on)), beta)
    _, _, amp_high, _ = syrinx._measure(float(syrinx.alpha_of(0.8, a_on)), beta)
    assert amp_low == 0.0
    assert amp_high > 0.2


@pytest.mark.parametrize("f0", [300.0, 1000.0, 4000.0, 9000.0, 15000.0])
@pytest.mark.parametrize("tonality", [0.2, 0.5, 0.9])
def test_pitch_follows_request(f0, tonality):
    y = _render(f0, tonality)
    steady = y[int(0.05 * FS) :]
    _, track = analysis.pitch_track(steady, FS, f0 / 1.6, f0 * 1.6, frame_s=max(0.01, 8 / f0))
    measured = np.nanmedian(track)
    assert measured == pytest.approx(f0, rel=0.01)


def _harmonic_ratio(y, f0):
    spec = np.abs(np.fft.rfft(y * np.hanning(len(y))))
    freqs = np.fft.rfftfreq(len(y), 1.0 / FS)
    fund = spec[(freqs > 0.8 * f0) & (freqs < 1.2 * f0)].max() ** 2
    upper = np.sum(spec[freqs > 1.5 * f0] ** 2)
    return upper / fund


def test_tonality_controls_harmonic_content():
    ratios = [
        _harmonic_ratio(_render(2000.0, t)[int(0.05 * FS) :], 2000.0) for t in (0.0, 0.5, 1.0)
    ]
    assert ratios[0] > ratios[1] > ratios[2]
    assert ratios[2] < 0.02


def test_effort_controls_level():
    rms = [
        np.sqrt(np.mean(_render(2000.0, 0.5, e)[int(0.05 * FS) :] ** 2)) for e in (0.1, 0.5, 1.0)
    ]
    assert rms[0] < 1e-6
    assert rms[0] < rms[1] < rms[2]


def test_two_uncoupled_voices_are_independent():
    n = int(0.2 * FS)

    def v(f):
        return {"f0": np.full(n, f), "effort": np.ones(n), "tonality": np.full(n, 0.9)}

    a, b = syrinx.render([v(1500.0), v(2700.0)], 0.0, FS, np.random.default_rng(0))
    single = syrinx.render([v(1500.0)], 0.0, FS, np.random.default_rng(0))[0]
    assert np.allclose(a, single, atol=1e-4)
    spec = np.abs(np.fft.rfft(b[int(0.05 * FS) :]))
    freqs = np.fft.rfftfreq(len(b[int(0.05 * FS) :]), 1.0 / FS)
    assert freqs[np.argmax(spec)] == pytest.approx(2700.0, rel=0.01)


def test_calibration_table_is_current():
    # A few points recomputed from the model must match the shipped table.
    cal = syrinx.calibration()
    for t in (0.25, 0.75):
        beta = float(syrinx.beta_of(t))
        alpha = float(syrinx.alpha_of(1.0, cal.alpha_on(t)))
        freq, _, amp, vamp = syrinx._measure(alpha, beta)
        assert freq == pytest.approx(float(cal.freq(t, 1.0)), rel=0.01)
        assert amp == pytest.approx(float(cal.full_amp(t)), rel=0.02)
        assert vamp == pytest.approx(float(cal.full_vamp(t)), rel=0.02)


@pytest.mark.parametrize("tonality", [0.1, 0.5, 0.9])
def test_velocity_source_is_brighter_with_same_pitch(tonality):
    pos = _render(1000.0, tonality)[int(0.05 * FS) :]
    vel = _render(1000.0, tonality, source="velocity")[int(0.05 * FS) :]
    assert _harmonic_ratio(vel, 1000.0) > 1.5 * _harmonic_ratio(pos, 1000.0)
    _, track = analysis.pitch_track(vel, FS, 600.0, 1600.0)
    assert np.nanmedian(track) == pytest.approx(1000.0, rel=0.01)
    assert 0.2 < np.max(np.abs(vel)) < 1.5


def test_unknown_source_rejected():
    with pytest.raises(ValueError):
        _render(1000.0, 0.5, source="pressure")


@pytest.mark.parametrize("bandwidth", [0.5, 3.0])
def test_roughness_noise_bandwidth_follows_setting(monkeypatch, bandwidth):
    seen = []
    original = syrinx.dsp.lowpass_noise

    def spy(n, rng, cutoff_hz, fs):
        seen.append(cutoff_hz)
        return original(n, rng, cutoff_hz, fs)

    monkeypatch.setattr(syrinx.dsp, "lowpass_noise", spy)
    n = int(0.05 * FS)
    v = {
        "f0": np.full(n, 400.0),
        "effort": np.ones(n),
        "tonality": np.full(n, 0.3),
        "roughness": 0.1,
    }
    syrinx.render([v], 0.0, FS, np.random.default_rng(0), roughness_bandwidth=bandwidth)
    assert seen == [pytest.approx(bandwidth * 400.0)]
