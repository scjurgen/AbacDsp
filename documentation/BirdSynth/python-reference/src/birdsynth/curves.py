"""Control curves: breakpoint envelopes over the normalized element time 0..1.

Accepted forms in the JSON score:

- a number: constant value
- a list of ``[t, value]`` pairs: linear interpolation
- ``{"points": [[t, v], ...], "curve": "linear" | "exp" | "smooth" | "step"}``
- ``{"from": a, "to": b, "curve": ...}``: shorthand for two points

``t`` runs from 0 (element start) to 1 (element end). Values outside the
first and last point are held constant. A dict form may carry a ``unit``
key; it is interpreted by the caller (see ``compose``), not here.
"""

import numpy as np

INTERPOLATIONS = ("linear", "exp", "smooth", "step")


class CurveError(ValueError):
    pass


def normalize_curve(spec, path="curve"):
    """Return ``(points, interpolation)`` with points as an (n, 2) float array."""
    if isinstance(spec, bool):
        raise CurveError(f"{path}: expected a number, list or object, got a boolean")
    if isinstance(spec, (int, float)):
        return np.array([[0.0, float(spec)], [1.0, float(spec)]]), "linear"
    interpolation = "linear"
    if isinstance(spec, dict):
        interpolation = spec.get("curve", "linear")
        if interpolation not in INTERPOLATIONS:
            raise CurveError(f"{path}.curve: must be one of {', '.join(INTERPOLATIONS)}")
        if "points" in spec:
            points = spec["points"]
        elif "from" in spec and "to" in spec:
            points = [[0.0, spec["from"]], [1.0, spec["to"]]]
        elif "value" in spec:
            points = [[0.0, spec["value"]], [1.0, spec["value"]]]
        else:
            raise CurveError(f"{path}: needs 'points', 'from'/'to' or 'value'")
    elif isinstance(spec, list):
        points = spec
    else:
        raise CurveError(f"{path}: expected a number, list or object")
    try:
        arr = np.array(points, dtype=np.float64)
    except (TypeError, ValueError) as exc:
        raise CurveError(f"{path}: points must be [t, value] number pairs") from exc
    if arr.ndim != 2 or arr.shape[1] != 2 or arr.shape[0] < 1:
        raise CurveError(f"{path}: points must be a non-empty list of [t, value] pairs")
    if np.any(np.diff(arr[:, 0]) < 0):
        raise CurveError(f"{path}: point times must be non-decreasing")
    if arr.shape[0] == 1:
        arr = np.array([[0.0, arr[0, 1]], [1.0, arr[0, 1]]])
    if interpolation == "exp" and np.any(arr[:, 1] <= 0):
        raise CurveError(f"{path}: 'exp' interpolation needs values > 0")
    return arr, interpolation


def evaluate(spec, n, path="curve"):
    """Sample the curve at ``n`` points spread evenly over 0..1."""
    points, interpolation = normalize_curve(spec, path)
    if n <= 0:
        return np.zeros(0)
    t = np.linspace(0.0, 1.0, n) if n > 1 else np.zeros(1)
    return evaluate_points(points, interpolation, t)


def evaluate_points(points, interpolation, t):
    tp = points[:, 0]
    vp = points[:, 1]
    if interpolation == "step":
        idx = np.searchsorted(tp, t, side="right") - 1
        return vp[np.clip(idx, 0, len(vp) - 1)]
    if interpolation == "exp":
        return np.exp(np.interp(t, tp, np.log(vp)))
    if interpolation == "smooth":
        idx = np.clip(np.searchsorted(tp, t, side="right") - 1, 0, len(tp) - 2)
        t0 = tp[idx]
        t1 = tp[idx + 1]
        span = np.where(t1 > t0, t1 - t0, 1.0)
        u = np.clip((t - t0) / span, 0.0, 1.0)
        w = 0.5 - 0.5 * np.cos(np.pi * u)
        out = vp[idx] + (vp[idx + 1] - vp[idx]) * w
        out = np.where(t <= tp[0], vp[0], out)
        return np.where(t >= tp[-1], vp[-1], out)
    return np.interp(t, tp, vp)


def curve_unit(spec, default):
    """Unit attached to a dict-form curve, or ``default``."""
    if isinstance(spec, dict):
        return spec.get("unit", default)
    return default


def periodic(shape, phase):
    """Unit amplitude periodic wave for a phase in cycles."""
    frac = np.mod(phase, 1.0)
    if shape == "sine":
        return np.sin(2.0 * np.pi * phase)
    if shape == "triangle":
        return 1.0 - 4.0 * np.abs(frac - 0.5)
    if shape == "saw":
        return 2.0 * frac - 1.0
    if shape == "saw_down":
        return 1.0 - 2.0 * frac
    if shape == "square":
        return np.where(frac < 0.5, 1.0, -1.0)
    raise CurveError(f"unknown modulation shape '{shape}'")


MOD_SHAPES = ("sine", "triangle", "saw", "saw_down", "square")
