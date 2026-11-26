"""Body size scaling: derive all size-dependent bird parameters from body mass.

Laws (M is body mass in kg; every exponent and every derived value can be
overridden in the score, which is how the laws are "bent" on purpose):

- base frequency  f = f_ref * (M / M_ref)^a, a = -0.4
  (Fletcher 2004, "A simple frequency-scaling rule for animal communication",
  JASA 115, 2334). f_ref = 4 kHz at M_ref = 20 g is a phenomenological anchor
  for the dominant frequency of a small songbird.
- trachea length  L = 16.77 * M^0.394 cm
  (Hinds and Calder 1971, "Tracheal dead space in the respiration of birds",
  Evolution 25, 429), times an elongation factor (Fitch 1999).
- time scale      s = (M / M_ref)^b, b = 0.2. Assumption, tuned by ear; no
  published law is used for the duration of song elements.
- beak length     l = 12 mm * (M / M_ref)^(1/3). Isometric assumption.
- beak resonance  c / (4 l), the open-end quarter wave of the beak tube.
- beak keratin modes for percussion: 5 kHz * (12 mm / l)^0.5. Assumption.
"""

import math
from dataclasses import dataclass, field

from .dsp import SPEED_OF_SOUND

REFERENCE_MASS_KG = 0.02
REFERENCE_FREQUENCY_HZ = 4000.0
FREQUENCY_EXPONENT = -0.4
TIME_EXPONENT = 0.2
TRACHEA_COEFF_M = 0.1677
TRACHEA_EXPONENT = 0.394
BEAK_REFERENCE_LENGTH_M = 0.012


@dataclass
class Bird:
    mass_kg: float
    base_frequency_hz: float
    time_scale: float
    # syrinx
    model: str = "normal_form"
    source: str = "position"
    coupling: float = 0.0
    turbulence: float = 0.04
    roughness: float = 0.0
    roughness_bandwidth: float = 0.5
    # trachea
    trachea_length_m: float = 0.036
    trachea_reflection: float = 0.6
    trachea_loss_hz: float = 8000.0
    # oropharyngeal-esophageal cavity
    oec_hz: float = 4000.0
    oec_q: float = 2.5
    oec_mix: float = 0.7
    oec_tracks_pitch: bool = True
    oec_ratio: float = 1.0
    # formants: list of (hz, q, gain_db)
    formants: list = field(default_factory=list)
    # eq: list of (hz, db)
    eq: list = field(default_factory=list)
    # beak
    beak_length_m: float = 0.012
    beak_resonance_hz: float = 7000.0
    gape: float = 0.5
    rest_gape: float = 0.1
    gape_tracks_pitch: bool = True
    radiation: float = 0.5
    beak_mode_hz: float = 5000.0
    pouch_hz: float = 0.0
    extras: dict = field(default_factory=dict)


def base_frequency(
    mass_kg,
    exponent=FREQUENCY_EXPONENT,
    ref_mass=REFERENCE_MASS_KG,
    ref_freq=REFERENCE_FREQUENCY_HZ,
):
    return ref_freq * (mass_kg / ref_mass) ** exponent


def time_scale(mass_kg, exponent=TIME_EXPONENT, ref_mass=REFERENCE_MASS_KG):
    return (mass_kg / ref_mass) ** exponent


def trachea_length(mass_kg, elongation=1.0):
    return TRACHEA_COEFF_M * mass_kg**TRACHEA_EXPONENT * elongation


def beak_length(mass_kg, ref_mass=REFERENCE_MASS_KG):
    return BEAK_REFERENCE_LENGTH_M * (mass_kg / ref_mass) ** (1.0 / 3.0)


def _get(d, key, default):
    value = d.get(key)
    return default if value is None else value


def _eq_points(spec, pitch_unit, f_base):
    if not spec:
        return []
    if isinstance(spec, dict):
        unit = spec.get("unit", pitch_unit)
        points = spec["points"]
    else:
        unit = pitch_unit
        points = spec
    scale = f_base if unit == "relative" else 1.0
    return [(float(f) * scale, float(db)) for f, db in points]


def resolve_bird(spec, pitch_unit="relative"):
    """Build a :class:`Bird` from the score's ``bird`` object (already validated).

    Formant frequencies are in ``pitch_unit`` (the score's default) unless a
    formant carries its own ``unit``; relative formants scale with the base
    frequency, so they follow the body size like the song does.
    """
    mass = float(spec.get("mass_kg", REFERENCE_MASS_KG))
    sc = spec.get("scaling", {})
    ref_mass = float(_get(sc, "reference_mass_kg", REFERENCE_MASS_KG))
    f_base = _get(spec, "base_frequency_hz", None)
    if f_base is None:
        f_base = base_frequency(
            mass,
            float(_get(sc, "frequency_exponent", FREQUENCY_EXPONENT)),
            ref_mass,
            float(_get(sc, "reference_frequency_hz", REFERENCE_FREQUENCY_HZ)),
        )
    t_scale = _get(spec, "time_scale", None)
    if t_scale is None:
        t_scale = time_scale(mass, float(_get(sc, "time_exponent", TIME_EXPONENT)), ref_mass)

    syr = spec.get("syrinx", {})
    tract = spec.get("tract", {})
    oec = tract.get("oec", {})
    beak = spec.get("beak", {})

    trachea = _get(tract, "trachea_length_m", None)
    if trachea is None:
        trachea = trachea_length(mass, float(_get(tract, "elongation", 1.0)))
    b_len = float(_get(beak, "length_m", beak_length(mass, ref_mass)))

    return Bird(
        mass_kg=mass,
        base_frequency_hz=float(f_base),
        time_scale=float(t_scale),
        model=_get(syr, "model", "normal_form"),
        source=_get(syr, "source", "position"),
        coupling=float(_get(syr, "coupling", 0.0)),
        turbulence=float(_get(syr, "turbulence", 0.04)),
        roughness_bandwidth=float(_get(syr, "roughness_bandwidth", 0.5)),
        roughness=float(_get(syr, "roughness", 0.0)),
        trachea_length_m=float(trachea),
        trachea_reflection=float(_get(tract, "reflection", 0.6)),
        trachea_loss_hz=float(_get(tract, "loss_hz", 2.0 * f_base + 4000.0)),
        oec_hz=float(_get(oec, "hz", f_base)),
        oec_q=float(_get(oec, "q", 2.5)),
        oec_mix=float(_get(oec, "mix", 0.7)),
        oec_tracks_pitch=bool(_get(oec, "tracks_pitch", True)),
        oec_ratio=float(_get(oec, "ratio", 1.0)),
        formants=[
            (
                float(fm["freq"]) * (f_base if fm.get("unit", pitch_unit) == "relative" else 1.0),
                float(fm.get("q", 5.0)),
                float(fm.get("gain_db", 0.0)),
            )
            for fm in tract.get("formants", [])
        ],
        eq=_eq_points(tract.get("eq"), pitch_unit, f_base),
        beak_length_m=b_len,
        beak_resonance_hz=float(_get(beak, "resonance_hz", SPEED_OF_SOUND / (4.0 * b_len))),
        gape=float(_get(beak, "gape", 0.5)),
        rest_gape=float(_get(beak, "rest_gape", 0.1)),
        gape_tracks_pitch=bool(_get(beak, "gape_tracks_pitch", True)),
        radiation=float(_get(beak, "radiation", 0.5)),
        beak_mode_hz=float(
            _get(beak, "mode_hz", 5000.0 * math.sqrt(BEAK_REFERENCE_LENGTH_M / b_len))
        ),
        pouch_hz=float(_get(beak, "pouch_hz", 0.0)),
    )


def describe(bird):
    """Human readable summary of the derived parameters (for the CLI)."""
    return (
        f"mass {bird.mass_kg:g} kg, base frequency {bird.base_frequency_hz:.0f} Hz, "
        f"time scale {bird.time_scale:.2f}, trachea {bird.trachea_length_m * 100:.1f} cm "
        f"(first resonance {SPEED_OF_SOUND / (4 * bird.trachea_length_m):.0f} Hz), "
        f"beak {bird.beak_length_m * 1000:.0f} mm"
    )
