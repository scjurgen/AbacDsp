"""Compare the C++ syrinx calibration table with the Python reference table.

Usage: python compare_calibration.py CPP_JSON PYTHON_JSON

Prints the largest difference per table and exits with 1 when one exceeds its tolerance.
Both tables are rounded to 6 decimals; the frequency is compared relative, the rest absolute.
"""

import json
import sys

import numpy as np

# key: (tolerance, relative)
TOLERANCES = {
    "tonality": (1e-9, False),
    "effort": (1e-9, False),
    "alpha_on": (2e-6, False),
    "freq": (1e-4, True),
    "mean": (1e-4, False),
    "amp": (1e-4, False),
    "vamp": (1e-3, False),
}


def main(argv):
    cpp = json.loads(open(argv[1]).read())
    ref = json.loads(open(argv[2]).read())
    failed = False
    for key, (tolerance, relative) in TOLERANCES.items():
        a = np.asarray(cpp[key], dtype=float)
        b = np.asarray(ref[key], dtype=float)
        diff = np.abs(a - b) / (np.abs(b) if relative else 1.0)
        worst = np.unravel_index(int(np.argmax(diff)), diff.shape)
        ok = float(diff.max()) <= tolerance
        failed |= not ok
        kind = "relative" if relative else "absolute"
        print(
            f"{key:9s} largest {kind} difference {diff.max():.2e} at {tuple(int(i) for i in worst)}"
            f" (tolerance {tolerance:.0e}) {'ok' if ok else 'FAILED'}"
        )
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
