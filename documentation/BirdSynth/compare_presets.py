    #!/usr/bin/env python3
"""Comparison of every preset with the Python prototype: BirdRenderCli against compose.render.

Both sides render dry (reverb off, the score's distance, mono, 48 kHz, score seed), are
normalized to their peak and aligned on their envelopes. Per preset: elements found in both,
onset and duration error of the matched elements, median onset interval, median f0 per voiced
element, low end and between-harmonic fill (birdref.body_stats), mean spectrum of the active
frames from 500 Hz to 10 kHz. Roughness, turbulence and the timeline's random draws differ
between the two random generators, so every metric is also computed for Python with two other
seeds against Python: the seed floor. A report only: the C++ version is the baseline, the
prototype makes no claim of correctness, so nothing is asserted.

Reverb: crow-caw at 10 m with mix 0.25 in every environment, the T20-based RT60 of the tail
after the last element and the wet energy over dry in three bands.

Writes generated/golden_report.md and golden_presets.png; exit code 1 only when a render fails.
Usage: compare_presets.py [--cli PATH] [name ...]
"""

import argparse
import copy
import json
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

import matplotlib
import numpy as np

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE / "python-reference/src"))
sys.path.insert(0, str(HERE / "reference-analysis"))

from birdref import body_stats  # noqa: E402
from birdsynth import analysis, compose, curves, schema, wavio  # noqa: E402

PRESETS = HERE / "python-reference/src/birdsynth/presets"
SCRIPTS = ROOT / "examples/birdsynth/base-scripts"
CLI = ROOT / "build-tests/examples/birdsynth/src/unittests/BirdRenderCli"
OUT = HERE / "generated/golden"
REPORT = HERE / "generated/golden_report.md"
CHART = HERE / "golden_presets.png"
FS = 48000
FLOOR_SEED_OFFSETS = (1, 2)
MATCH_S = 0.05
MIN_VOICED_S = 0.06
REVERB_PRESET = "crow-caw"
REVERB_ENVIRONMENTS = ("open", "forest", "reed_bed", "cave")
REVERB_TAIL_S = 3.0
BANDS = ((0.0, 300.0, "< 300 Hz"), (300.0, 3000.0, "0.3 - 3 kHz"), (3000.0, 24000.0, "> 3 kHz"))

# metric: (unit, label); every metric is an absolute deviation.
METRICS = {
    "onset_ms": ("ms", "onset error, max"),
    "duration_ms": ("ms", "duration error, max"),
    "ioi_pct": ("%", "median onset interval"),
    "f0_cents": ("cents", "median f0 per element, max"),
    "low_db": ("dB", "low end"),
    "fill_db": ("dB", "between-harmonic fill"),
    "spectrum_db": ("dB", "mean spectrum 0.5 - 10 kHz, max"),
}


@dataclass
class Signal:
    audio: np.ndarray
    calls: list = field(default_factory=list)


def scaled(score, environment, tail_s=None):
    s = copy.deepcopy(score)
    env = dict(s.get("environment", {}))
    env.update(environment)
    s["environment"] = env
    s.setdefault("format", {})["channels"] = 1
    if tail_s is not None:
        s["format"]["tail_s"] = tail_s
    return s


def python_render(score, seed):
    return compose.render(score, seed=seed, sample_rate=FS)


def cpp_render(cli, name, score, seconds, seed, tag):
    env = score.get("environment", {})
    wav = OUT / f"{name}-{tag}.wav"
    command = [str(cli), str(SCRIPTS / f"{name}.lua"), f"{seconds:.4f}", str(wav)]
    command += ["--seed", str(seed), "--environment", env.get("reverb", "none")]
    command += ["--distance", str(env.get("distance_m", 0.0)), "--mix", str(env.get("mix", 0.25))]
    command += ["--channels", "1"]
    run = subprocess.run(command, capture_output=True, text=True, check=False)
    if run.returncode != 0:
        raise RuntimeError(f"{name}: {run.stderr.strip()}")
    data, _ = wavio.read(wav)
    return data if data.ndim == 1 else data.mean(axis=1)


def envelope(x):
    n = int(0.005 * FS)
    return np.sqrt(np.convolve(x * x, np.ones(n) / n, mode="same"))


def aligned(x, ref, max_lag_s=0.1):
    """x shifted onto ref by the envelope correlation within max_lag_s."""
    a, b = envelope(x), envelope(ref)
    max_lag = int(max_lag_s * FS)
    lags = range(-max_lag, max_lag + 1, 4)

    def score(lag):
        u, v = a[max(lag, 0) :], b[max(-lag, 0) :]
        n = min(len(u), len(v))
        return float(np.dot(u[:n], v[:n]))

    lag = lags[int(np.argmax([score(lag) for lag in lags]))]
    shifted = x[lag:] if lag >= 0 else np.concatenate([np.zeros(-lag), x])
    return np.pad(shifted, (0, max(len(ref) - len(shifted), 0)))[: len(ref)]


def prepared(x):
    x = x / max(float(np.max(np.abs(x))), 1e-12)
    on, off, _, _ = analysis.segment(x, FS, range_db=22.0, min_len_s=0.02)
    return Signal(x, list(zip(on, off, strict=True)))


@dataclass
class Expected:
    start: float
    end: float
    hz: np.ndarray

    def at(self, t):
        u = (t - self.start) / max(self.end - self.start, 1e-9)
        return float(np.interp(u, np.linspace(0.0, 1.0, len(self.hz)), self.hz))


def expected_pitches(score, events, base_hz):
    """The score's pitch curve (first voice, without fm) of every syllable event."""
    default = schema.validate(copy.deepcopy(score))["units"].get("pitch", "relative")
    out = []
    for ev in events:
        spec = ev.spec
        if spec.get("type") != "syllable":
            continue
        p = next(iter(spec.get("voices", [])), {}).get("pitch", spec.get("pitch", 1.0))
        scale = base_hz if curves.curve_unit(p, default) == "relative" else 1.0
        hz = curves.evaluate(p, 256) * scale * ev.pitch_mult
        out.append(Expected(ev.start, ev.start + ev.duration, hz))
    return out


def event_of(expected, onset, offset):
    mid = 0.5 * (onset + offset)
    hits = [e for e in expected if e.start - 0.03 <= mid <= e.end + 0.03]
    return min(hits, key=lambda e: abs(0.5 * (e.start + e.end) - mid), default=None)


def matched(sig, ref):
    pairs = []
    for c, d in ref.calls:
        best = min(sig.calls, key=lambda e, c=c: abs(e[0] - c), default=None)
        if best is not None and abs(best[0] - c) <= MATCH_S:
            pairs.append((best, (c, d)))
    return pairs


def pitch_offset_cents(x, element, event, shift):
    """Median of the tracked f0 against the score curve over the element's middle 70 %.

    Each frame searches -4 to +4 semitones around the curve, so sweeps over an octave and
    low voices (frame of at least 2.5 periods) are tracked without octave errors.
    """
    onset, offset = element
    margin = 0.15 * (offset - onset)
    cents = []
    for t in np.arange(onset + margin, offset - margin, 0.005):
        f_expected = event.at(t + shift)
        lo, hi = 0.8 * f_expected, min(1.25 * f_expected, 0.45 * FS)
        frame_s = max(0.025, 2.5 / lo)
        start = int((t - 0.5 * frame_s) * FS)
        frame = x[max(start, 0) : start + int(frame_s * FS)]
        if start < 0 or len(frame) < int(frame_s * FS) or lo >= hi:
            continue
        _, f0 = analysis.pitch_track(frame, FS, lo, hi, frame_s=frame_s, hop_s=frame_s)
        if np.isfinite(f0[0]):
            cents.append(1200.0 * np.log2(f0[0] / f_expected))
    return float(np.median(cents)) if cents else np.nan


def mean_spectrum(x, calls, n=2048):
    acc = np.zeros(n // 2 + 1)
    count = 0
    for onset, offset in calls:
        seg = x[int(onset * FS) : int(offset * FS)]
        for i in range(0, len(seg) - n, n // 4):
            acc += np.abs(np.fft.rfft(seg[i : i + n] * np.hanning(n))) ** 2
            count += 1
    db = 10.0 * np.log10(acc / max(count, 1) + 1e-20)
    return np.fft.rfftfreq(n, 1.0 / FS), db - db.max()


def body(x, element, f0_hz):
    """Low end and between-harmonic fill of one element of at least 0.2 s."""
    onset, offset = element
    if f0_hz is None or offset - onset < 0.2:
        return np.nan, np.nan
    low_band = (0.25 * f0_hz[0], 0.8 * f0_hz[0])
    mid_band = (f0_hz[0], min(10.0 * f0_hz[1], 0.45 * FS))
    with np.errstate(all="ignore"):
        try:
            return body_stats(x, FS, [(onset, offset - onset)], f0_hz, low_band, mid_band)
        except (ValueError, IndexError):
            return np.nan, np.nan


def nanmedian(values):
    v = np.array(values, dtype=float)
    return float(np.nanmedian(v)) if np.isfinite(v).any() else np.nan


def nanmax_abs(values):
    v = np.abs(np.array(values, dtype=float))
    return float(np.nanmax(v)) if np.isfinite(v).any() else np.nan


def metrics(sig, ref, expected):
    """Deviations of sig against ref; NaN where the metric does not apply."""
    pairs = matched(sig, ref)
    out = {"elements": f"{len(sig.calls)} / {len(ref.calls)}, {len(pairs)} matched"}
    out["onset_ms"] = nanmax_abs([1000 * (a[0] - b[0]) for a, b in pairs]) if pairs else np.nan
    out["duration_ms"] = (
        nanmax_abs([1000 * ((a[1] - a[0]) - (b[1] - b[0])) for a, b in pairs]) if pairs else np.nan
    )
    if len(sig.calls) > 1 and len(ref.calls) > 1:
        ioi = np.median(np.diff([c[0] for c in sig.calls])) / np.median(
            np.diff([c[0] for c in ref.calls])
        )
        out["ioi_pct"] = abs(100.0 * (ioi - 1.0))
    else:
        out["ioi_pct"] = np.nan
    cents, body_sig, body_ref = [], [], []
    for a, b in pairs:
        event = event_of(expected, *b)
        if event is None or b[1] - b[0] < MIN_VOICED_S:
            continue
        cents.append(
            pitch_offset_cents(sig.audio, a, event, b[0] - a[0])
            - pitch_offset_cents(ref.audio, b, event, 0.0)
        )
        f0_hz = 0.8 * float(event.hz.min()), min(1.25 * float(event.hz.max()), 0.45 * FS)
        body_sig.append(body(sig.audio, a, f0_hz))
        body_ref.append(body(ref.audio, b, f0_hz))
    out["f0_cents"] = nanmax_abs(cents) if cents else np.nan
    for i, key in enumerate(("low_db", "fill_db")):
        sig_value = nanmedian([v[i] for v in body_sig])
        ref_value = nanmedian([v[i] for v in body_ref])
        out[key] = abs(sig_value - ref_value)
    f, sig_db = mean_spectrum(sig.audio, sig.calls)
    _, ref_db = mean_spectrum(ref.audio, ref.calls)
    band = (f >= 500.0) & (f <= 10000.0) & (ref_db > -40.0)
    out["spectrum_db"] = float(np.max(np.abs(sig_db - ref_db)[band])) if band.any() else np.nan
    return out


def compare_preset(cli, name):
    raw = json.loads((PRESETS / f"{name}.json").read_text())
    score = scaled(raw, {"reverb": "none"})
    seed = max(1, raw.get("seed", 1))
    base = python_render(score, seed)
    ref = prepared(base.audio)
    expected = expected_pitches(score, base.events, base.bird.base_frequency_hz)
    cpp = prepared(aligned(cpp_render(cli, name, score, base.duration, seed, "dry"), base.audio))
    result = {"cpp": metrics(cpp, ref, expected), "floor": {}}
    for offset in FLOOR_SEED_OFFSETS:
        alt = prepared(aligned(python_render(score, seed + offset).audio, base.audio))
        for key, value in metrics(alt, ref, expected).items():
            if key in METRICS:
                previous = result["floor"].get(key, np.nan)
                result["floor"][key] = (
                    np.nanmax([previous, value]) if np.isfinite([previous, value]).any() else np.nan
                )
    print(f"{name}: " + ", ".join(f"{k} {v:.1f}" for k, v in result["cpp"].items() if k in METRICS))
    return result


def tail_rt60(x, start_s):
    """T20 of the Schroeder decay of x after start_s, extrapolated to 60 dB."""
    tail = x[int(start_s * FS) :]
    edc = np.cumsum((tail**2)[::-1])[::-1]
    db = 10.0 * np.log10(edc / max(edc[0], 1e-30) + 1e-30)
    i5, i25 = np.argmax(db <= -5.0), np.argmax(db <= -25.0)
    if i25 <= i5:
        return np.nan
    slope = (db[i25] - db[i5]) / ((i25 - i5) / FS)
    return -60.0 / slope


def band_energy_db(wet, dry):
    n = max(len(wet), len(dry))
    f = np.fft.rfftfreq(n, 1.0 / FS)
    pw, pd = np.abs(np.fft.rfft(wet, n)) ** 2, np.abs(np.fft.rfft(dry, n)) ** 2
    return [
        10.0 * np.log10(pw[(f >= lo) & (f < hi)].sum() / max(pd[(f >= lo) & (f < hi)].sum(), 1e-30))
        for lo, hi, _ in BANDS
    ]


def reverb_report(cli):
    raw = json.loads((PRESETS / f"{REVERB_PRESET}.json").read_text())
    seed = max(1, raw.get("seed", 1))
    rows = []
    for environment in REVERB_ENVIRONMENTS:
        sides = {}
        for side in ("python", "cpp"):
            renders = {}
            for reverb in ("none", environment):
                score = scaled(
                    raw, {"reverb": reverb, "distance_m": 10.0, "mix": 0.25}, REVERB_TAIL_S
                )
                py = python_render(score, seed)
                audio = (
                    py.audio
                    if side == "python"
                    else cpp_render(cli, REVERB_PRESET, score, py.duration, seed, reverb)
                )
                renders[reverb] = audio
            last = max(ev.start + ev.duration for ev in py.events)
            sides[side] = (
                tail_rt60(renders[environment], last + 0.05),
                band_energy_db(renders[environment], renders["none"]),
            )
        rows.append((environment, sides))
        rt_python, rt_cpp = sides["python"][0], sides["cpp"][0]
        print(f"reverb {environment}: RT60 python {rt_python:.2f} s, cpp {rt_cpp:.2f} s")
    return rows


def fmt(value, unit=""):
    return "-" if not np.isfinite(value) else f"{value:.1f}{unit}"


def write_report(results, reverb_rows):
    lines = [
        "# Comparison with the Python prototype",
        "",
        "C++ deviation from Python (in brackets the seed floor: Python against itself with other",
        "seeds). Reported only, nothing is asserted.",
        "",
    ]
    head = (
        "| preset | elements C++ / Python | "
        + " | ".join(f"{label} ({unit})" for unit, label in METRICS.values())
        + " |"
    )
    lines += [head, "|" + "---|" * (len(METRICS) + 2)]
    for name, r in results.items():
        cells = [f"{fmt(r['cpp'][k])} ({fmt(r['floor'].get(k, np.nan))})" for k in METRICS]
        lines.append(f"| {name} | {r['cpp']['elements']} | " + " | ".join(cells) + " |")
    lines += [
        "",
        f"Reverb, {REVERB_PRESET} at 10 m, mix 0.25: RT60 of the tail (T20) and wet over dry",
        "energy per band, Python / C++.",
        "",
    ]
    lines += [
        "| environment | RT60 (s) | " + " | ".join(label for _, _, label in BANDS) + " |",
        "|---|---|" + "---|" * len(BANDS),
    ]
    for environment, sides in reverb_rows:
        (rt_p, bands_p), (rt_c, bands_c) = sides["python"], sides["cpp"]
        cells = [f"{fmt(p)} / {fmt(c)}" for p, c in zip(bands_p, bands_c, strict=True)]
        lines.append(f"| {environment} | {fmt(rt_p)} / {fmt(rt_c)} | " + " | ".join(cells) + " |")
    REPORT.write_text("\n".join(lines) + "\n")
    print(f"wrote {REPORT}")


def write_chart(results):
    names = list(results)
    keys = list(METRICS)
    fig, axes = plt.subplots(len(keys), 1, figsize=(12, 2.4 * len(keys)), dpi=130, sharex=True)
    x = np.arange(len(names))
    for ax, key in zip(axes, keys, strict=True):
        unit, label = METRICS[key]
        cpp = [results[n]["cpp"][key] for n in names]
        floor = [results[n]["floor"].get(key, np.nan) for n in names]
        ax.bar(x - 0.2, cpp, 0.38, color="#257de0", label="C++ vs Python")
        ax.bar(x + 0.2, floor, 0.38, color="#f47230", label="Python, other seeds")
        ax.set_ylabel(unit)
        ax.set_title(label, fontsize=9, loc="left")
        ax.grid(axis="y", alpha=0.3)
        ax.spines[["top", "right"]].set_visible(False)
    axes[0].legend(fontsize=8, ncols=2, loc="upper right")
    axes[-1].set_xticks(x, names, rotation=30, ha="right", fontsize=8)
    fig.suptitle(
        "Deviation from the Python prototype per preset (no bar: not measured)", fontsize=10
    )
    fig.tight_layout()
    fig.savefig(CHART)
    print(f"wrote {CHART}")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--cli", type=Path, default=CLI)
    parser.add_argument("names", nargs="*", help="preset names (default: all)")
    args = parser.parse_args()
    names = args.names or sorted(p.stem for p in PRESETS.glob("*.json"))
    OUT.mkdir(parents=True, exist_ok=True)
    results = {name: compare_preset(args.cli, name) for name in names}
    write_report(results, reverb_report(args.cli))
    write_chart(results)


if __name__ == "__main__":
    main()
