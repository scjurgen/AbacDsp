"""Optional numba acceleration for the per-sample loops.

When numba is not installed the decorated functions run as plain Python,
which gives identical results but is roughly 50 to 200 times slower.
"""

try:
    from numba import njit as _numba_njit

    HAVE_NUMBA = True
except ImportError:  # pragma: no cover - depends on the environment
    _numba_njit = None
    HAVE_NUMBA = False


def njit(func):
    """Compile ``func`` with numba if available, otherwise return it unchanged."""
    if HAVE_NUMBA:
        return _numba_njit(cache=True)(func)
    return func
