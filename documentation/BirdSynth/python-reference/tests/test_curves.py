import numpy as np
import pytest

from birdsynth import curves


def test_constant():
    assert np.allclose(curves.evaluate(0.5, 10), 0.5)


def test_linear_endpoints_and_hold():
    y = curves.evaluate([[0.2, 1.0], [0.8, 3.0]], 101)
    assert y[0] == pytest.approx(1.0)
    assert y[50] == pytest.approx(2.0)
    assert y[-1] == pytest.approx(3.0)


def test_exp_is_geometric():
    y = curves.evaluate({"from": 1.0, "to": 4.0, "curve": "exp"}, 3)
    assert y[1] == pytest.approx(2.0)


def test_smooth_is_monotonic_with_zero_slope_at_ends():
    y = curves.evaluate({"points": [[0, 0], [1, 1]], "curve": "smooth"}, 1001)
    assert np.all(np.diff(y) >= -1e-12)
    assert y[1] - y[0] < 1e-5


def test_step():
    y = curves.evaluate({"points": [[0, 1], [0.5, 2]], "curve": "step"}, 5)
    assert list(y) == [1, 1, 2, 2, 2]


@pytest.mark.parametrize(
    "bad",
    [
        True,
        "x",
        [[0, 1, 2]],
        [[1, 0], [0, 1]],
        {"points": [[0, -1], [1, 1]], "curve": "exp"},
        {"curve": "linear"},
    ],
)
def test_invalid_curves(bad):
    with pytest.raises(curves.CurveError):
        curves.normalize_curve(bad)


@pytest.mark.parametrize("shape", curves.MOD_SHAPES)
def test_periodic_range(shape):
    y = curves.periodic(shape, np.linspace(0, 3, 1000))
    assert y.max() <= 1.0 + 1e-12 and y.min() >= -1.0 - 1e-12
