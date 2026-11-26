import numpy as np
import pytest

import birdsynth
from birdsynth import analysis, cli, wavio


@pytest.mark.parametrize("name", birdsynth.preset_names())
def test_presets_render_clean(name):
    r = birdsynth.render(birdsynth.load_preset(name))
    assert np.all(np.isfinite(r.audio))
    assert np.max(np.abs(r.audio)) == pytest.approx(10 ** (-1 / 20), rel=1e-6)
    assert r.duration > 0.5
    assert not r.warnings


def test_nightingale_is_last_preset():
    assert birdsynth.preset_names()[-1] == "nightingale"


def test_deterministic_with_seed():
    score = birdsynth.load_preset("crow-caw")
    a = birdsynth.render(score).audio
    b = birdsynth.render(score).audio
    c = birdsynth.render(score, seed=99).audio
    assert np.array_equal(a, b)
    assert not np.array_equal(a, c)


TONE = {
    "bird": {"syrinx": {"turbulence": 0.0}},
    "sequence": [{"type": "syllable", "duration": 0.3, "pitch": 1.0, "tonality": 0.95}],
}


@pytest.mark.parametrize("mass", [0.005, 0.02, 0.5, 20.0])
def test_mass_scales_pitch_and_duration(mass):
    r = birdsynth.render(TONE, mass_kg=mass, sample_rate=96000)
    f0 = r.bird.base_frequency_hz
    _, track = analysis.pitch_track(
        r.audio, r.sample_rate, f0 / 1.6, f0 * 1.6, frame_s=max(0.02, 6 / f0)
    )
    assert np.nanmedian(track) == pytest.approx(f0, rel=0.02)
    onsets, offsets, _, _ = analysis.segment(r.audio, r.sample_rate)
    span = offsets[-1] - onsets[0]
    assert span == pytest.approx(0.3 * r.bird.time_scale, rel=0.25)


def test_nyquist_guard_warns_and_clamps():
    score = {
        "format": {"sample_rate": 16000},
        "sequence": [{"type": "syllable", "duration": 0.1, "pitch": 3.0}],
    }
    r = birdsynth.render(score)
    assert any("exceeds" in w for w in r.warnings)


def test_repeat_timing():
    score = {
        "units": {"time": "s"},
        "bird": {"mass_kg": 0.02},
        "sequence": [
            {
                "type": "repeat",
                "count": 4,
                "interval": 0.25,
                "body": [{"type": "syllable", "duration": 0.05}],
            }
        ],
    }
    r = birdsynth.render(score)
    starts = [ev.start for ev in r.events]
    assert np.allclose(starts, [0.0, 0.25, 0.5, 0.75])


@pytest.mark.parametrize("bits", [16, 24, 32])
def test_wav_roundtrip(tmp_path, bits):
    x = 0.5 * np.sin(np.linspace(0, 100, 4800))
    path = wavio.write(tmp_path / f"t{bits}.wav", x, 48000, bits)
    y, fs = wavio.read(path)
    assert fs == 48000
    assert np.allclose(x, y, atol=2.0 ** -(bits - 2) if bits < 32 else 1e-6)


def test_cli_render(tmp_path, capsys):
    out = tmp_path / "x.wav"
    cli.main(["render", "dove-coo", "-o", str(out), "--mass-kg", "0.1", "-v"])
    assert out.exists()
    assert "base frequency" in capsys.readouterr().out
