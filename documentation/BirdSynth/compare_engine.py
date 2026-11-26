"""Compare a whole crow-caw render of the C++ BirdEngine (EngineExplore) with the Python reference.

Usage:
    python compare_engine.py export DATA_DIR
    python compare_engine.py compare DATA_DIR OUT.png

export writes the expanded timeline of the preset (start s, pitch, effort, duration and gain
modifiers per caw) for EngineExplore. compare renders the preset in Python and compares the two
after normalizing both to their peak and aligning them on their envelopes: the elements
(onsets, durations), the median f0 of every caw and the mean spectrum of the active frames
(from 500 Hz to 10 kHz where it lies within 40 dB of its peak). Roughness and turbulence are
random on both sides, so only these statistics are compared, not the waveforms. The roughness
makes the pitch wander, so the median f0 of a caw differs from render to render: the script
also reports how far Python differs from itself with other seeds (pitch modifiers removed).
"""

import sys
from pathlib import Path

import birdsynth
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
from birdsynth import analysis, plot  # noqa: E402

FS = 48000
F0_RANGE = (220.0, 480.0)


def export(data):
    result = birdsynth.render(birdsynth.load_preset("crow-caw"))
    ts = result.bird.time_scale
    lines = []
    for ev in result.events:
        duration_mult = ev.duration / (ev.spec["duration"] * ts)
        mods = f"{ev.pitch_mult:.9f} {ev.effort_mult:.9f} {duration_mult:.9f} {ev.gain:.9f}"
        lines.append(f"{ev.start:.9f} {mods}")
    (data / "engine_crow_events.txt").write_text("\n".join(lines) + "\n")
    print(f"exported {len(lines)} events")


def envelope(x):
    n = int(0.005 * FS)
    return np.sqrt(np.convolve(x * x, np.ones(n) / n, mode="same"))


def aligned(cpp, ref, max_lag_s=0.1):
    """cpp shifted onto ref by the envelope correlation within max_lag_s (the caws look alike)."""
    a, b = envelope(cpp)[: 4 * FS], envelope(ref)[: 4 * FS]
    max_lag = int(max_lag_s * FS)
    lags = range(-max_lag, max_lag + 1, 4)

    def score(lag):
        x, y = a[max(lag, 0) :], b[max(-lag, 0) :]
        n = min(len(x), len(y))
        return float(np.dot(x[:n], y[:n]))

    scores = [score(lag) for lag in lags]
    lag = lags[int(np.argmax(scores))]
    return (cpp[lag:], lag) if lag >= 0 else (np.concatenate([np.zeros(-lag), cpp]), lag)


def elements(x):
    on, off, _, _ = analysis.segment(x, FS, range_db=22)
    return [(a, b) for a, b in zip(on, off, strict=True) if b - a > 0.15]


def median_f0(x, onset, offset):
    seg = x[int((onset + 0.06) * FS) : int((offset - 0.06) * FS)]
    _, track = analysis.pitch_track(seg, FS, *F0_RANGE, frame_s=0.025, hop_s=0.0025)
    return float(np.nanmedian(track))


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


def python_seed_spread(score, base, seeds=(17, 18, 19)):
    """Largest |cents| between the caws of base and renders with other seeds, modifiers removed."""
    base_calls = elements(base.audio)
    worst = 0.0
    for seed in seeds:
        alt = birdsynth.render(score, seed=seed)
        pairs = zip(elements(alt.audio), base_calls, alt.events, base.events, strict=False)
        for (a, b), (c, d), ea, eb in pairs:
            measured = 1200.0 * np.log2(median_f0(alt.audio, a, b) / median_f0(base.audio, c, d))
            worst = max(worst, abs(measured - 1200.0 * np.log2(ea.pitch_mult / eb.pitch_mult)))
    return worst


def compare(data, out):
    score = birdsynth.load_preset("crow-caw")
    base = birdsynth.render(score)
    ref = base.audio
    cpp, lag = aligned(np.fromfile(data / "engine_crow.f32", dtype=np.float32).astype(float), ref)
    ref = ref / np.max(np.abs(ref))
    cpp = cpp / np.max(np.abs(cpp))
    ref_calls, cpp_calls = elements(ref), elements(cpp)
    print(f"latency {lag} samples, elements {len(cpp_calls)} / {len(ref_calls)}")
    worst_onset = worst_length = worst_cents = 0.0
    for (a, b), (c, d) in zip(cpp_calls, ref_calls, strict=False):
        worst_onset = max(worst_onset, abs(a - c))
        worst_length = max(worst_length, abs((b - a) / (d - c) - 1.0))
        cents = 1200.0 * np.log2(median_f0(cpp, a, b) / median_f0(ref, c, d))
        worst_cents = max(worst_cents, abs(cents))
    spread = python_seed_spread(score, base)
    print(
        f"onsets within {1000 * worst_onset:.1f} ms, durations within {100 * worst_length:.1f} %, "
        f"median f0 within {worst_cents:.1f} cents (Python against itself, other seeds: "
        f"{spread:.1f} cents)"
    )
    f, ref_db = mean_spectrum(ref, ref_calls)
    _, cpp_db = mean_spectrum(cpp, cpp_calls)
    band = (f >= 500.0) & (f <= 10000.0) & (ref_db > -40.0)
    spectrum_diff = float(np.max(np.abs(cpp_db - ref_db)[band]))
    print(f"mean spectrum within {spectrum_diff:.1f} dB from 500 Hz to 10 kHz")

    fig = plt.figure(figsize=(14, 10), dpi=110)
    grid = fig.add_gridspec(3, 2)
    for row, (x, title) in enumerate(((ref, "Python reference"), (cpp, "C++ BirdEngine"))):
        ax = fig.add_subplot(grid[row, :])
        freqs, t, db = plot.spectrogram_data(x[: int(3.0 * FS)], FS, max_freq=10000, window_s=0.01)
        ax.pcolormesh(t, freqs / 1000.0, db, vmin=-70, vmax=0, cmap="magma", shading="auto")
        ax.set_title(f"crow-caw, {title}", fontsize=9)
        ax.set_ylabel("kHz")
    ax = fig.add_subplot(grid[2, 0])
    keep = f < 10000.0
    ax.plot(f[keep], ref_db[keep], lw=2.5, color="#bbbbbb", label="Python")
    ax.plot(f[keep], cpp_db[keep], lw=0.9, color="#c0392b", label="C++")
    ax.set_ylim(-60, 2)
    ax.set_title(
        f"mean spectrum of the caws: within {spectrum_diff:.1f} dB, 500 Hz to 10 kHz", fontsize=9
    )
    ax.set_xlabel("Hz")
    ax.grid(alpha=0.3)
    ax.legend(fontsize=8)
    ax = fig.add_subplot(grid[2, 1])
    for x, colour, width in ((ref, "#bbbbbb", 2.5), (cpp, "#c0392b", 0.9)):
        t, track = analysis.pitch_track(
            x[: int(3.0 * FS)], FS, *F0_RANGE, frame_s=0.025, hop_s=0.005
        )
        ax.plot(t, track, ".", ms=width * 1.5, color=colour)
    title = f"f0: median per caw within {worst_cents:.1f} cents (Python seeds: {spread:.1f})"
    ax.set_title(title, fontsize=9)
    ax.set_xlabel("s")
    ax.set_ylabel("Hz")
    ax.grid(alpha=0.3)
    fig.tight_layout()
    fig.savefig(out)
    print(out)


def main(argv):
    if argv[1] == "export":
        export(Path(argv[2]))
    else:
        compare(Path(argv[2]), argv[3])


if __name__ == "__main__":
    main(sys.argv)
