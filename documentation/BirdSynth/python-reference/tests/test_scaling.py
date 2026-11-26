import pytest

from birdsynth import scaling


def test_reference_bird():
    b = scaling.resolve_bird({"mass_kg": 0.02})
    assert b.base_frequency_hz == pytest.approx(4000.0)
    assert b.time_scale == pytest.approx(1.0)


def test_hinds_calder_trachea():
    # L = 16.77 M^0.394 cm (Hinds and Calder 1971); 12 t gives about 6.8 m (Wedel 2013).
    assert scaling.trachea_length(12000.0) == pytest.approx(6.78, rel=0.01)


def test_fletcher_exponent():
    # Ten times the mass lowers the frequency by 10^-0.4.
    ratio = scaling.base_frequency(0.2) / scaling.base_frequency(0.02)
    assert ratio == pytest.approx(10**-0.4)


def test_monotonic_in_mass():
    masses = [0.001, 0.01, 0.1, 1.0, 10.0, 100.0, 1000.0]
    birds = [scaling.resolve_bird({"mass_kg": m}) for m in masses]
    for a, b in zip(birds, birds[1:], strict=False):
        assert b.base_frequency_hz < a.base_frequency_hz
        assert b.time_scale > a.time_scale
        assert b.trachea_length_m > a.trachea_length_m
        assert b.beak_mode_hz < a.beak_mode_hz


def test_overrides_and_bending():
    b = scaling.resolve_bird(
        {
            "mass_kg": 100.0,
            "base_frequency_hz": 9000.0,
            "scaling": {"time_exponent": 0.0},
            "tract": {"elongation": 3.0, "oec": {"hz": 777.0}},
            "beak": {"length_m": 0.05},
        }
    )
    assert b.base_frequency_hz == 9000.0
    assert b.time_scale == 1.0
    assert b.trachea_length_m == pytest.approx(3.0 * scaling.trachea_length(100.0))
    assert b.oec_hz == 777.0
    assert b.beak_length_m == 0.05


def test_formants_relative_follow_base_frequency():
    spec = {
        "mass_kg": 2.0,
        "tract": {"formants": [{"freq": 2.0, "q": 4}, {"freq": 3000, "unit": "hz"}]},
    }
    b = scaling.resolve_bird(spec)
    assert b.formants[0] == pytest.approx((2.0 * b.base_frequency_hz, 4.0, 0.0))
    assert b.formants[1] == pytest.approx((3000.0, 5.0, 0.0))
    b_hz = scaling.resolve_bird(spec, pitch_unit="hz")
    assert b_hz.formants[0][0] == pytest.approx(2.0)


def test_eq_points_relative_and_absolute():
    b = scaling.resolve_bird({"mass_kg": 2.0, "tract": {"eq": [[2.0, -3.0], [4.0, -9.0]]}})
    fb = b.base_frequency_hz
    assert [f for f, _ in b.eq] == pytest.approx([2.0 * fb, 4.0 * fb])
    assert [d for _, d in b.eq] == [-3.0, -9.0]
    b = scaling.resolve_bird({"tract": {"eq": {"unit": "hz", "points": [[3000, -6]]}}})
    assert b.eq == [(3000.0, -6.0)]
    assert scaling.resolve_bird({}).eq == [] and scaling.resolve_bird({}).roughness_bandwidth == 0.5
