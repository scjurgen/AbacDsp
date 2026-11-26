"""Score loading and validation.

The score is plain JSON. Validation checks structure, types and ranges and
rejects unknown keys (to catch typos), reporting the path of the offending
value, e.g. ``sequence[3].pitch.points``. Library references (``ref``) are
resolved here, so later stages see complete elements.
"""

import copy
import json
from pathlib import Path

from . import curves
from .percussion import KINDS as BEAK_KINDS
from .sources.noise import NOISE_KINDS


class ScoreError(ValueError):
    pass


TOP_KEYS = {"description", "format", "seed", "units", "bird", "environment", "sequence", "library"}
FORMAT_KEYS = {"sample_rate", "bit_depth", "channels", "normalize_dbfs", "oversample", "tail_s"}
UNITS_KEYS = {"time", "pitch"}
BIRD_KEYS = {"mass_kg", "base_frequency_hz", "time_scale", "scaling", "syrinx", "tract", "beak"}
SCALING_KEYS = {
    "frequency_exponent",
    "time_exponent",
    "reference_mass_kg",
    "reference_frequency_hz",
}
SYRINX_KEYS = {"model", "source", "coupling", "turbulence", "roughness", "roughness_bandwidth"}
SOURCES = ("position", "velocity")
FORMANT_KEYS = {"freq", "unit", "q", "gain_db"}
TRACT_KEYS = {"trachea_length_m", "elongation", "reflection", "loss_hz", "oec", "formants", "eq"}
OEC_KEYS = {"hz", "q", "mix", "tracks_pitch", "ratio"}
BEAK_KEYS = {
    "length_m",
    "resonance_hz",
    "gape",
    "rest_gape",
    "gape_tracks_pitch",
    "radiation",
    "mode_hz",
    "pouch_hz",
}
ENV_KEYS = {"distance_m", "temperature_c", "humidity_pct", "reverb", "mix", "pan"}

COMMON_KEYS = {"type", "at", "gap", "time_unit", "gain_db", "label", "ref"}
VOICE_KEYS = {"pitch", "effort", "tonality", "roughness", "fm", "am", "gain_db"}
ELEMENT_KEYS = {
    "syllable": COMMON_KEYS
    | VOICE_KEYS
    | {"duration", "turbulence", "gape", "voices", "coupling", "model", "jitter"},
    "noise": COMMON_KEYS | {"kind", "duration", "effort", "center", "bandwidth", "level", "gape"},
    "beak": COMMON_KEYS | {"kind", "count", "duration", "rate_hz", "jitter", "strength", "pouch"},
    "silence": COMMON_KEYS | {"duration"},
    "repeat": COMMON_KEYS
    | {
        "count",
        "body",
        "interval",
        "spacing",
        "jitter",
        "accelerando",
        "pitch_step_semitones",
        "effort_step",
        "vary",
    },
    "group": COMMON_KEYS | {"body"},
}
MOD_KEYS = {"rate_hz", "depth_semitones", "depth", "shape", "phase"}
VARY_KEYS = {"pitch_semitones", "effort", "duration"}
MODELS = ("normal_form", "tonal")
TIME_UNITS = ("relative", "s")
PITCH_UNITS = ("relative", "hz")
MAX_REF_DEPTH = 8


def _err(path, msg):
    raise ScoreError(f"{path}: {msg}")


def _check_keys(obj, allowed, path):
    if not isinstance(obj, dict):
        _err(path, "expected an object")
    unknown = sorted(set(obj) - allowed)
    if unknown:
        _err(path, f"unknown key(s) {', '.join(unknown)}; allowed: {', '.join(sorted(allowed))}")


def _num(obj, key, path, lo=None, hi=None, required=False, integer=False):
    if key not in obj or obj[key] is None:
        if required:
            _err(f"{path}.{key}", "is required")
        return
    v = obj[key]
    if isinstance(v, bool) or not isinstance(v, (int, float)):
        _err(f"{path}.{key}", f"expected a number, got {type(v).__name__}")
    if integer and int(v) != v:
        _err(f"{path}.{key}", "expected an integer")
    if lo is not None and v < lo:
        _err(f"{path}.{key}", f"must be >= {lo}, got {v}")
    if hi is not None and v > hi:
        _err(f"{path}.{key}", f"must be <= {hi}, got {v}")


def _choice(obj, key, choices, path):
    if key in obj and obj[key] not in choices:
        _err(f"{path}.{key}", f"must be one of {', '.join(map(str, choices))}, got {obj[key]!r}")


def _bool(obj, key, path):
    if key in obj and not isinstance(obj[key], bool):
        _err(f"{path}.{key}", "expected true or false")


def _curve(obj, key, path, positive=False, units=None):
    if key not in obj:
        return
    spec = obj[key]
    try:
        points, _ = curves.normalize_curve(spec, f"{path}.{key}")
    except curves.CurveError as exc:
        raise ScoreError(str(exc)) from None
    if positive and (points[:, 1] <= 0).any():
        _err(f"{path}.{key}", "values must be > 0")
    if isinstance(spec, dict):
        allowed = {"points", "curve", "from", "to", "value"} | ({"unit"} if units else set())
        _check_keys(spec, allowed, f"{path}.{key}")
        if units:
            _choice(spec, "unit", units, f"{path}.{key}")


def _modulation(obj, key, path):
    if key not in obj:
        return
    m = obj[key]
    p = f"{path}.{key}"
    _check_keys(m, MOD_KEYS, p)
    _num(m, "rate_hz", p, lo=0.0, required=True)
    _num(m, "depth_semitones", p, lo=0.0, hi=48.0)
    _num(m, "depth", p, lo=0.0, hi=1.0)
    _num(m, "phase", p)
    _choice(m, "shape", curves.MOD_SHAPES, p)


def _voice_fields(v, path):
    _curve(v, "pitch", path, positive=True, units=PITCH_UNITS)
    _curve(v, "effort", path)
    _curve(v, "tonality", path)
    _num(v, "roughness", path, lo=0.0, hi=4.0)
    _num(v, "gain_db", path, lo=-96.0, hi=24.0)
    _modulation(v, "fm", path)
    _modulation(v, "am", path)


def _eq(spec, path):
    """``[[freq, db], ...]`` or ``{"unit": ..., "points": [[freq, db], ...]}``."""
    if isinstance(spec, dict):
        _check_keys(spec, {"unit", "points"}, path)
        _choice(spec, "unit", PITCH_UNITS, path)
        points = spec.get("points")
        path = f"{path}.points"
    else:
        points = spec
    if not isinstance(points, list) or not points:
        _err(path, "must be a non-empty list of [frequency, dB] pairs")
    last = 0.0
    for i, pt in enumerate(points):
        ok = (
            isinstance(pt, list)
            and len(pt) == 2
            and all(isinstance(v, (int, float)) and not isinstance(v, bool) for v in pt)
        )
        if not ok:
            _err(f"{path}[{i}]", "expected a [frequency, dB] pair of numbers")
        if pt[0] <= last:
            _err(f"{path}[{i}]", "frequencies must be > 0 and increasing")
        if not -80.0 <= pt[1] <= 24.0:
            _err(f"{path}[{i}]", "dB must be within -80..24")
        last = pt[0]


def resolve_refs(item, library, path, depth=0):
    """Merge a ``ref`` element with its library entry (item keys win)."""
    if not isinstance(item, dict):
        _err(path, "expected an element object")
    if "ref" not in item:
        return item
    name = item["ref"]
    if depth > MAX_REF_DEPTH:
        _err(path, f"reference chain too deep at '{name}'")
    if name not in library:
        _err(f"{path}.ref", f"unknown library element '{name}'")
    base = resolve_refs(copy.deepcopy(library[name]), library, f"library.{name}", depth + 1)
    merged = {**base, **{k: v for k, v in item.items() if k != "ref"}}
    return merged


def _element(item, library, path):
    item = resolve_refs(item, library, path)
    kind = item.get("type")
    if kind not in ELEMENT_KEYS:
        _err(f"{path}.type", f"must be one of {', '.join(ELEMENT_KEYS)}, got {kind!r}")
    _check_keys(item, ELEMENT_KEYS[kind], path)
    _num(item, "at", path, lo=0.0)
    _num(item, "gap", path)
    _num(item, "gain_db", path, lo=-96.0, hi=24.0)
    _choice(item, "time_unit", TIME_UNITS, path)
    if kind == "syllable":
        _num(item, "duration", path, lo=1e-4, required=True)
        _voice_fields(item, path)
        _num(item, "turbulence", path, lo=0.0, hi=4.0)
        _num(item, "coupling", path, lo=0.0, hi=2.0)
        _num(item, "jitter", path, lo=0.0, hi=4.0)
        _curve(item, "gape", path)
        _choice(item, "model", MODELS, path)
        if "voices" in item:
            voices = item["voices"]
            if not isinstance(voices, list) or not 1 <= len(voices) <= 2:
                _err(f"{path}.voices", "must be a list of one or two voice objects")
            for i, v in enumerate(voices):
                _check_keys(v, VOICE_KEYS, f"{path}.voices[{i}]")
                _voice_fields(v, f"{path}.voices[{i}]")
    elif kind == "noise":
        if item.get("kind") not in NOISE_KINDS:
            _err(f"{path}.kind", f"must be one of {', '.join(NOISE_KINDS)}")
        _num(item, "duration", path, lo=1e-4, required=True)
        _curve(item, "effort", path)
        _curve(item, "gape", path)
        _num(item, "center", path, lo=0.01)
        _num(item, "bandwidth", path, lo=0.1, hi=10.0)
        _num(item, "level", path, lo=0.0)
    elif kind == "beak":
        if item.get("kind") not in BEAK_KINDS:
            _err(f"{path}.kind", f"must be one of {', '.join(BEAK_KINDS)}")
        _num(item, "count", path, lo=1, hi=10000, integer=True)
        _num(item, "duration", path, lo=1e-3)
        _num(item, "jitter", path, lo=0.0, hi=0.9)
        _num(item, "pouch", path, lo=0.0, hi=1.0)
        rate = item.get("rate_hz")
        if rate is not None:
            vals = rate if isinstance(rate, list) else [rate]
            if len(vals) not in (1, 2) or any(
                isinstance(r, bool) or not isinstance(r, (int, float)) or r <= 0 for r in vals
            ):
                _err(f"{path}.rate_hz", "must be a positive number or [start, end]")
        s = item.get("strength")
        if s is not None and not isinstance(s, (int, float, list)):
            _err(f"{path}.strength", "must be a number or a list of numbers")
    elif kind == "silence":
        _num(item, "duration", path, lo=0.0, required=True)
    elif kind in ("repeat", "group"):
        if kind == "repeat":
            _num(item, "count", path, lo=1, hi=10000, integer=True, required=True)
            _num(item, "interval", path, lo=1e-4)
            _num(item, "spacing", path)
            if "interval" in item and "spacing" in item:
                _err(
                    path,
                    "give either 'interval' (onset to onset) or 'spacing' (end to start), not both",
                )
            _num(item, "jitter", path, lo=0.0, hi=0.9)
            _num(item, "accelerando", path, lo=0.1, hi=10.0)
            _num(item, "pitch_step_semitones", path, lo=-24.0, hi=24.0)
            _num(item, "effort_step", path, lo=0.1, hi=10.0)
            if "vary" in item:
                _check_keys(item["vary"], VARY_KEYS, f"{path}.vary")
                for k in VARY_KEYS:
                    _num(item["vary"], k, f"{path}.vary", lo=0.0, hi=12.0)
        body = item.get("body")
        if not isinstance(body, list) or not body:
            _err(f"{path}.body", "must be a non-empty list of elements")
        item["body"] = [_element(b, library, f"{path}.body[{i}]") for i, b in enumerate(body)]
    return item


def validate(score):
    """Validate ``score`` (a dict) and return a copy with all refs resolved."""
    score = copy.deepcopy(score)
    _check_keys(score, TOP_KEYS, "score")
    fmt = score.setdefault("format", {})
    _check_keys(fmt, FORMAT_KEYS, "format")
    _num(fmt, "sample_rate", "format", lo=8000, hi=384000, integer=True)
    _choice(fmt, "bit_depth", (16, 24, 32), "format")
    _choice(fmt, "channels", (1, 2), "format")
    _num(fmt, "normalize_dbfs", "format", lo=-60.0, hi=0.0)
    _num(fmt, "oversample", "format", lo=1, hi=16, integer=True)
    _num(fmt, "tail_s", "format", lo=0.0, hi=30.0)
    _num(score, "seed", "score", integer=True)
    units = score.setdefault("units", {})
    _check_keys(units, UNITS_KEYS, "units")
    _choice(units, "time", TIME_UNITS, "units")
    _choice(units, "pitch", PITCH_UNITS, "units")

    bird = score.setdefault("bird", {})
    _check_keys(bird, BIRD_KEYS, "bird")
    _num(bird, "mass_kg", "bird", lo=1e-5, hi=1e5)
    _num(bird, "base_frequency_hz", "bird", lo=1.0, hi=100000.0)
    _num(bird, "time_scale", "bird", lo=0.01, hi=100.0)
    for key, allowed in (
        ("scaling", SCALING_KEYS),
        ("syrinx", SYRINX_KEYS),
        ("tract", TRACT_KEYS),
        ("beak", BEAK_KEYS),
    ):
        if key in bird:
            _check_keys(bird[key], allowed, f"bird.{key}")
    syr = bird.get("syrinx", {})
    _choice(syr, "model", MODELS, "bird.syrinx")
    _choice(syr, "source", SOURCES, "bird.syrinx")
    _num(syr, "coupling", "bird.syrinx", lo=0.0, hi=2.0)
    _num(syr, "turbulence", "bird.syrinx", lo=0.0, hi=4.0)
    _num(syr, "roughness", "bird.syrinx", lo=0.0, hi=4.0)
    _num(syr, "roughness_bandwidth", "bird.syrinx", lo=0.05, hi=20.0)
    tract = bird.get("tract", {})
    _num(tract, "trachea_length_m", "bird.tract", lo=0.0, hi=100.0)
    _num(tract, "elongation", "bird.tract", lo=0.1, hi=50.0)
    _num(tract, "reflection", "bird.tract", lo=0.0, hi=0.98)
    _num(tract, "loss_hz", "bird.tract", lo=10.0)
    if "formants" in tract:
        fms = tract["formants"]
        if not isinstance(fms, list):
            _err("bird.tract.formants", "must be a list of formant objects")
        for i, fm in enumerate(fms):
            p = f"bird.tract.formants[{i}]"
            _check_keys(fm, FORMANT_KEYS, p)
            _num(fm, "freq", p, lo=1e-3, required=True)
            _num(fm, "q", p, lo=0.3, hi=100.0)
            _num(fm, "gain_db", p, lo=-80.0, hi=24.0)
            _choice(fm, "unit", PITCH_UNITS, p)
    if "eq" in tract:
        _eq(tract["eq"], "bird.tract.eq")
    if "oec" in tract:
        _check_keys(tract["oec"], OEC_KEYS, "bird.tract.oec")
        _num(tract["oec"], "hz", "bird.tract.oec", lo=10.0)
        _num(tract["oec"], "q", "bird.tract.oec", lo=0.3, hi=30.0)
        _num(tract["oec"], "mix", "bird.tract.oec", lo=0.0, hi=1.0)
        _num(tract["oec"], "ratio", "bird.tract.oec", lo=0.1, hi=10.0)
        _bool(tract["oec"], "tracks_pitch", "bird.tract.oec")
    beak = bird.get("beak", {})
    for k in ("gape", "rest_gape", "radiation"):
        _num(beak, k, "bird.beak", lo=0.0, hi=1.0)
    for k in ("length_m", "resonance_hz", "mode_hz", "pouch_hz"):
        _num(beak, k, "bird.beak", lo=0.0)
    _bool(beak, "gape_tracks_pitch", "bird.beak")

    env = score.setdefault("environment", {})
    _check_keys(env, ENV_KEYS, "environment")
    _num(env, "distance_m", "environment", lo=0.0, hi=10000.0)
    _num(env, "mix", "environment", lo=0.0, hi=1.0)
    _num(env, "pan", "environment", lo=-1.0, hi=1.0)
    _num(env, "humidity_pct", "environment", lo=0.0, hi=100.0)
    _num(env, "temperature_c", "environment", lo=-40.0, hi=60.0)
    _choice(env, "reverb", ("none", "open", "forest", "reed_bed", "cave"), "environment")

    library = score.setdefault("library", {})
    if not isinstance(library, dict):
        _err("library", "expected an object of named elements")
    seq = score.get("sequence")
    if not isinstance(seq, list) or not seq:
        _err("sequence", "must be a non-empty list of elements")
    score["sequence"] = [_element(item, library, f"sequence[{i}]") for i, item in enumerate(seq)]
    return score


def load(path):
    path = Path(path)
    try:
        data = json.loads(path.read_text())
    except json.JSONDecodeError as exc:
        raise ScoreError(
            f"{path}: invalid JSON at line {exc.lineno} column {exc.colno}: {exc.msg}"
        ) from None
    return validate(data)
