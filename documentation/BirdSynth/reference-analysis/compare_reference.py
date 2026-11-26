"""Compare rendered presets with real recordings of similar species.

Usage:
    python compare_reference.py --reference-dir DIR [--out out/compare]
                                [--presets name ...] [--window 10]

DIR holds recordings named by (German) species name, e.g. ``nachtigall.mp3``
(see ``refdata.REFERENCES``). MP3 files are decoded with ``sox`` (or ``ffmpeg`` as
fallback) into ``cache/``. For every preset with a reference, the reference material
is either the confirmed time ranges (checked by ear: one bird, no overlapping calls)
or, when no ranges are known, the loudest ``window`` seconds of the recording. The
loudest window is only a fallback: in recordings of flocks it tends to pick
overlapping calls of several birds. Ranges can be given on the command line with
``--range preset=t0-t1,t0-t1``. The reference is compared with the rendered preset:
side-by-side spectrograms (``<out>/<preset>.png``) and a feature table
(``<out>/report.md``). Recordings and anything derived from them stay in ``cache/``
and ``out/``, which are not committed.
"""

import argparse
import sys
from pathlib import Path

import birdsynth
import numpy as np
from birdsynth import analysis

import refdata

FEATURES = [
    ("element_s_median", "element (s)", "{:.3f}"),
    ("ioi_s_median", "onset interval (s)", "{:.3f}"),
    ("peak_hz_p10", "peak f p10 (Hz)", "{:.0f}"),
    ("peak_hz_median", "peak f median (Hz)", "{:.0f}"),
    ("peak_hz_p90", "peak f p90 (Hz)", "{:.0f}"),
    ("band_lo_hz", "band 5% (Hz)", "{:.0f}"),
    ("band_hi_hz", "band 95% (Hz)", "{:.0f}"),
    ("flatness_median", "flatness", "{:.4f}"),
]


def loudest_window(x, fs, seconds):
    n = min(int(seconds * fs), len(x))
    hop = max(int(0.25 * fs), 1)
    if len(x) <= n:
        return x, 0.0
    energy = np.array([np.sum(x[i : i + n] ** 2) for i in range(0, len(x) - n, hop)])
    i0 = int(np.argmax(energy)) * hop
    return x[i0 : i0 + n], i0 / fs


def plot_pair(name, syn, fs_syn, ref, fs_ref, ref_label, out_png):
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from birdsynth.plot import spectrogram_data

    max_f = 12000
    fig, axes = plt.subplots(2, 1, figsize=(13, 6.5), dpi=100)
    for ax, (x, fs, title) in zip(
        axes, [(syn, fs_syn, f"birdsynth preset: {name}"), (ref, fs_ref, ref_label)], strict=True
    ):
        f, t, db = spectrogram_data(x, fs, max_freq=max_f, window_s=0.008)
        ax.pcolormesh(t, f / 1000.0, db, vmin=-70, vmax=0, cmap="magma", shading="auto")
        ax.set_title(title, fontsize=10)
        ax.set_ylabel("kHz")
    axes[1].set_xlabel("time (s)")
    fig.tight_layout()
    fig.savefig(out_png)
    plt.close(fig)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--reference-dir", required=True, type=Path)
    p.add_argument("--out", default=refdata.OUT_DIR / "compare", type=Path)
    p.add_argument("--presets", nargs="*", default=list(refdata.REFERENCES))
    p.add_argument("--window", type=float, default=10.0)
    p.add_argument(
        "--range",
        action="append",
        default=[],
        metavar="PRESET=T0-T1,...",
        help="reference time ranges for a preset (overrides the built-in ones)",
    )
    args = p.parse_args(argv)
    overrides = {}
    for item in args.range:
        name, text = item.split("=", 1)
        overrides[name] = refdata.parse_ranges(text)

    args.out.mkdir(parents=True, exist_ok=True)
    rows = []
    for name in args.presets:
        entry = refdata.REFERENCES.get(name)
        ranges = overrides.get(name, entry.ranges if entry else ())
        src = refdata.find_recording(args.reference_dir, entry.stem) if entry else None
        if src is None:
            print(f"{name}: no reference recording found, skipped", file=sys.stderr)
            continue
        ref, fs_ref = refdata.read_mono(refdata.decode(src))
        if ranges:
            ref_win = refdata.cut_ranges(ref, fs_ref, ranges)
            where = "sections " + ", ".join(f"{a:g}-{b:g} s" for a, b in ranges)
        else:
            ref_win, t0 = loudest_window(ref, fs_ref, args.window)
            where = f"loudest {args.window:g} s, from {t0:.1f} s"
        result = birdsynth.render(birdsynth.load_preset(name))
        syn = result.audio if result.audio.ndim == 1 else result.audio.mean(axis=1)
        f_syn = analysis.features(syn, result.sample_rate, max_freq=16000)
        f_ref = analysis.features(ref_win, fs_ref, max_freq=16000)
        plot_pair(
            name,
            syn,
            result.sample_rate,
            ref_win,
            fs_ref,
            f"reference: {src.name}, {where}",
            args.out / f"{name}.png",
        )
        rows.append((name, f"{src.name} ({where})", f_syn, f_ref))
        print(f"{name}: compared with {src.name}")

    lines = [
        "# Presets compared with reference recordings",
        "",
        "Values: preset / reference. The reference column says which part of the "
        "recording was used.",
        "",
    ]
    header = "| preset | reference | " + " | ".join(label for _, label, _ in FEATURES) + " |"
    lines += [header, "|" + "---|" * (len(FEATURES) + 2)]
    for name, ref_name, fs_, fr in rows:
        cells = []
        for key, _, fmt in FEATURES:
            a = fmt.format(fs_[key]) if key in fs_ else "-"
            b = fmt.format(fr[key]) if key in fr else "-"
            cells.append(f"{a} / {b}")
        lines.append(f"| {name} | {ref_name} | " + " | ".join(cells) + " |")
    report = args.out / "report.md"
    report.write_text("\n".join(lines) + "\n")
    print(report)


if __name__ == "__main__":
    main()
