import numpy as np
import pytest
from scipy import signal

from birdsynth import dsp
from birdsynth.tract import beak, eq, formants, oec, trachea

FS = 192000


def _response(y):
    spec = np.abs(np.fft.rfft(y))
    return np.fft.rfftfreq(len(y), 1.0 / FS), spec


@pytest.mark.parametrize("length", [0.036, 0.3, 1.8])
def test_trachea_resonances_match_quarter_wave(length):
    imp = np.zeros(FS)
    imp[0] = 1.0
    y = trachea.process(imp, length, 0.9, 20000.0, FS)
    freqs, spec = _response(y)
    for f_theory in trachea.resonances(length, 3):
        if f_theory > 20000:
            continue
        band = (freqs > 0.8 * f_theory) & (freqs < 1.2 * f_theory)
        f_peak = freqs[band][np.argmax(spec[band])]
        assert f_peak == pytest.approx(f_theory, rel=0.02)


def test_trachea_loop_matches_iir_reference():
    x = np.random.default_rng(0).standard_normal(20000)
    b, a = trachea.coefficients(0.1, 0.7, 6000.0, FS)
    ref = (1.0 - 0.5 * 0.7) * signal.lfilter(b, a, x)
    assert np.allclose(trachea.process(x, 0.1, 0.7, 6000.0, FS), ref, atol=1e-9)


def test_oec_peak_at_center():
    imp = np.zeros(FS // 4)
    imp[0] = 1.0
    y = oec.process(imp, np.full(len(imp), 3000.0), 4.0, 1.0, FS)
    freqs, spec = _response(y)
    assert freqs[np.argmax(spec)] == pytest.approx(3000.0, rel=0.02)
    assert spec.max() == pytest.approx(1.0, rel=0.02)


def test_beak_cutoff_rises_with_gape():
    cut = beak.cutoff(np.array([0.0, 0.3, 0.6, 1.0]), 7000.0)
    assert np.all(np.diff(cut) > 0)
    noise = np.random.default_rng(1).standard_normal(FS // 2)
    energies = []
    for g in (0.05, 0.9):
        y = beak.process(noise, np.full(len(noise), g), 7000.0, 0.0, 0.002, FS)
        freqs, spec = _response(y)
        energies.append(np.sum(spec[freqs > 8000] ** 2) / np.sum(spec**2))
    assert energies[1] > 3 * energies[0]


def test_svf_modes_unity_and_stable():
    x = np.random.default_rng(2).standard_normal(50000)
    fc = np.geomspace(100.0, 80000.0, len(x))
    for mode in (dsp.MODE_LOWPASS, dsp.MODE_BANDPASS, dsp.MODE_HIGHPASS):
        y = dsp.svf(x, fc, 0.7, FS, mode)
        assert np.all(np.isfinite(y))
        assert np.max(np.abs(y)) < 20.0


def test_formant_bank_peaks_and_valley():
    imp = np.zeros(FS // 4)
    imp[0] = 1.0
    y = formants.process(imp, [(1500.0, 7.0, 0.0), (6000.0, 3.0, -10.0)], FS)
    freqs, spec = _response(y)
    db = 20 * np.log10(spec + 1e-12)
    f1 = freqs[np.argmax(np.where(freqs < 3000, spec, 0))]
    assert f1 == pytest.approx(1500.0, rel=0.02)

    def at(f):
        return db[np.argmin(np.abs(freqs - f))]

    assert at(1500.0) == pytest.approx(0.0, abs=0.5)
    assert at(6000.0) == pytest.approx(-10.0, abs=1.0)
    assert at(3500.0) < at(6000.0) - 3.0  # valley between the formants


def test_formant_bank_edge_cases():
    x = np.random.default_rng(3).standard_normal(1000)
    assert formants.process(x, [], FS) is x
    assert formants.process(x, [(0.47 * FS, 5.0, 0.0)], FS) is x


def test_eq_curve_interpolates_in_log_frequency_and_holds_ends():
    pts = [(1000.0, 0.0), (4000.0, -12.0)]
    g = 20 * np.log10(eq.gain_curve(np.array([100.0, 1000.0, 2000.0, 4000.0, 9000.0]), pts))
    assert g == pytest.approx([0.0, 0.0, -6.0, -12.0, -12.0], abs=1e-9)


def test_eq_process_attenuates_tones_as_specified():
    t = np.arange(FS // 2) / FS
    x = np.sin(2 * np.pi * 1000 * t) + np.sin(2 * np.pi * 4000 * t)
    y = eq.process(x, [(1000.0, 0.0), (4000.0, -20.0)], FS)
    spec_x = np.abs(np.fft.rfft(x))
    spec_y = np.abs(np.fft.rfft(y))
    f = np.fft.rfftfreq(len(x), 1 / FS)
    for fc, db in ((1000, 0.0), (4000, -20.0)):
        k = np.argmin(np.abs(f - fc))
        assert 20 * np.log10(spec_y[k] / spec_x[k]) == pytest.approx(db, abs=0.2)
    assert eq.process(x, [], FS) is x
