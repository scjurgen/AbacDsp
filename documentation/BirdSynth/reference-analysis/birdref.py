"""Measure reference recordings against birdsynth renders (the workflow that tuned the crow).

Usage:
    python birdref.py ranges
    python birdref.py decode   --reference-dir DIR [--preset NAME ...]
    python birdref.py segment  --reference-dir DIR [--preset NAME] [--range-db 22]
    python birdref.py spectrum --reference-dir DIR [--preset NAME] [--render] [WAV ...]
                               [--peaks N]
    python birdref.py body     --reference-dir DIR [--preset NAME] [--render] [WAV ...]
    python birdref.py periodicity --reference-dir DIR [--preset NAME] [--render] [WAV ...]
    python birdref.py pitch    --reference-dir DIR [--preset NAME] [--render] [WAV ...]
    python birdref.py eq       --reference-dir DIR [--preset NAME]

The reference side always uses the confirmed calls of the preset's recording (``ranges``
lists them). Synthetic WAVs are segmented into calls automatically; ``--render`` adds a
fresh render of the preset. Plots and renders go to ``out/`` (not committed).
"""

import argparse
import copy
import json
import sys
from pathlib import Path

import birdsynth
import numpy as np
from birdsynth import analysis, plot, scaling, wavio
from scipy import ndimage, signal

import refdata

MAX_PLOT_HZ = 10000.0


def mean_spectrum(x, fs, calls, n=2048):
    """Mean power spectrum (dB, peak at 0) over the Hann frames inside the calls."""
    acc = np.zeros(n // 2 + 1)
    count = 0
    win = np.hanning(n)
    for onset, dur in calls:
        seg = x[int(onset * fs) : int((onset + dur) * fs)]
        for i in range(0, len(seg) - n, n // 4):
            acc += np.abs(np.fft.rfft(seg[i : i + n] * win)) ** 2
            count += 1
    f = np.fft.rfftfreq(n, 1.0 / fs)
    db = 10.0 * np.log10(acc / max(count, 1) + 1e-20)
    return f, db - db.max()


def periodicity(x, fs, calls, f0_hz, frame_s=0.03, trim_s=0.05):
    """Median normalized autocorrelation peak in the f0 lag range (1: periodic, 0: noise).

    The autocorrelation is divided by the window's own (Boersma 1993).
    """
    n = int(frame_s * fs)
    win = np.hanning(n)
    acw = np.correlate(win, win, "full")[n - 1 :]
    acw /= acw[0]
    lo, hi = int(fs / f0_hz[1]), int(fs / f0_hz[0])
    vals = []
    for onset, dur in calls:
        seg = x[int((onset + trim_s) * fs) : int((onset + dur - trim_s) * fs)]
        for i in range(0, len(seg) - n, n // 2):
            fr = (seg[i : i + n] - seg[i : i + n].mean()) * win
            ac = np.correlate(fr, fr, "full")[n - 1 :]
            if ac[0] > 0:
                vals.append(np.max(ac[lo : hi + 1] / ac[0] / acw[lo : hi + 1]))
    return float(np.median(vals)) if vals else float("nan")


def body_stats(x, fs, calls, f0_hz, low_band, mid_band, trim_s=0.05, frame_s=0.04):
    """Low end (``low_band`` against ``mid_band``) and between-harmonic fill (spectrum
    halfway between the harmonics in ``mid_band`` against their peaks), dB medians.
    """
    n = int(frame_s * fs)
    win = np.hanning(n)
    f = np.fft.rfftfreq(8 * n, 1.0 / fs)
    low, fill = [], []
    for onset, dur in calls:
        seg = x[int((onset + trim_s) * fs) : int((onset + dur - trim_s) * fs)]
        for i in range(0, len(seg) - n, n // 2):
            fr = seg[i : i + n]
            _, track = analysis.pitch_track(fr, fs, *f0_hz, frame_s=0.03, hop_s=0.03)
            if not np.isfinite(track).any():
                continue
            f0 = np.nanmedian(track)
            sp = np.abs(np.fft.rfft(fr * win, 8 * n)) ** 2

            def band(lo, hi, sp=sp):
                return sp[(f >= lo) & (f < hi)].sum()

            low.append(10.0 * np.log10(band(*low_band) / band(*mid_band)))
            ks = range(int(np.ceil(mid_band[0] / f0)), int(mid_band[1] / f0) + 1)
            peaks = [sp[np.abs(f - k * f0) < 0.12 * f0].max() for k in ks]
            gaps = [np.median(sp[np.abs(f - (k + 0.5) * f0) < 0.15 * f0]) for k in ks]
            if peaks:
                fill.append(10.0 * np.log10(np.mean(gaps) / np.mean(peaks)))
    return float(np.median(low)), float(np.median(fill))


def pitch_stats(x, fs, calls, f0_hz, trim_s=0.06, smooth_frames=40):
    """Median f0 (Hz), wander and frame-to-frame jitter (cents), medians over the calls.

    wander: spread of the f0 track around its own 100 ms moving average.
    """
    medians, wanders, jitters, tracks = [], [], [], []
    for onset, dur in calls:
        seg = x[int((onset + trim_s) * fs) : int((onset + dur - trim_s) * fs)]
        t, track = analysis.pitch_track(seg, fs, *f0_hz, frame_s=0.025, hop_s=0.0025)
        tracks.append((t, track))
        v = track[np.isfinite(track)]
        if len(v) < 50:
            continue
        cents = 1200.0 * np.log2(v / np.median(v))
        medians.append(np.median(v))
        wanders.append(np.std(cents - ndimage.uniform_filter1d(cents, smooth_frames)))
        jitters.append(np.median(np.abs(np.diff(cents))))
    if not medians:
        return float("nan"), float("nan"), float("nan"), tracks
    return float(np.median(medians)), float(np.median(wanders)), float(np.median(jitters)), tracks


def base_frequency(score):
    units = score.get("units", {})
    bird = scaling.resolve_bird(score.get("bird", {}), units.get("pitch", "relative"))
    return bird.base_frequency_hz


def render_score(score, name):
    result = birdsynth.render(score)
    path = refdata.OUT_DIR / f"{name}.wav"
    wavio.write(path, result.audio, result.sample_rate, 24)
    return path


def synthetic_inputs(args, ref):
    """``(label, x, fs, calls)`` for the given WAVs and, with ``--render``, the preset."""
    paths = [Path(p) for p in args.wav]
    if args.render:
        paths.append(render_score(birdsynth.load_preset(args.preset), args.preset))
    items = []
    for path in paths:
        x, fs = refdata.read_mono(path)
        calls = refdata.detect_calls(x, fs, ref.min_call_s)
        items.append((path.name, x, fs, calls))
    return items


def reference_input(args):
    ref, x, fs, src = refdata.load_recording(args.reference_dir, args.preset)
    return ref, (f"{src.name} ({len(refdata.reference_calls(ref, x, fs))} calls)", x, fs)


def all_inputs(args):
    ref, (label, x, fs) = reference_input(args)
    items = [(label, x, fs, refdata.reference_calls(ref, x, fs))]
    return ref, items + synthetic_inputs(args, ref)


def plt_figure(*args, **kwargs):
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    return plt, *plt.subplots(*args, **kwargs)


def save(plt, fig, name):
    refdata.OUT_DIR.mkdir(parents=True, exist_ok=True)
    path = refdata.OUT_DIR / name
    fig.tight_layout()
    fig.savefig(path)
    plt.close(fig)
    print(path)


def cmd_ranges(args):
    for preset, ref in refdata.REFERENCES.items():
        ranges = ", ".join(f"{a:g}-{b:g}" for a, b in ref.ranges) or "none (loudest window)"
        calls = f"{len(ref.calls)} confirmed calls" if ref.calls else "calls detected"
        print(f"{preset:20s} {ref.stem:20s} ranges: {ranges}; {calls}")


def cmd_decode(args):
    for preset in args.presets or list(refdata.REFERENCES):
        src = refdata.find_recording(args.reference_dir, refdata.REFERENCES[preset].stem)
        if src is None:
            print(f"{preset}: no recording found", file=sys.stderr)
            continue
        print(f"{preset}: {refdata.decode(src)}")


def cmd_segment(args):
    ref, x, fs, src = refdata.load_recording(args.reference_dir, args.preset)
    ranges = ref.ranges or [(0.0, len(x) / fs)]
    plt, fig, axes = plt_figure(len(ranges), 1, figsize=(15, 2.6 * len(ranges)), dpi=100)
    found = []
    for ax, (t0, t1) in zip(np.atleast_1d(axes), ranges, strict=True):
        seg = x[int(t0 * fs) : int(t1 * fs)]
        calls = refdata.detect_calls(seg, fs, ref.min_call_s, args.range_db, offset_s=t0)
        found += calls
        f, t, db = plot.spectrogram_data(seg, fs, max_freq=11000, window_s=0.006)
        ax.pcolormesh(t + t0, f / 1000.0, db, vmin=-65, vmax=0, cmap="magma", shading="auto")
        for onset, dur in calls:
            ax.axvspan(onset, onset + dur, color="#ffffff", alpha=0.15)
        ax.set_ylabel("kHz")
    np.atleast_1d(axes)[-1].set_xlabel("time (s)")
    save(plt, fig, f"segment-{args.preset}.png")
    print(f"{src.name}: {len(found)} calls longer than {ref.min_call_s:g} s")
    print("calls=(" + ", ".join(f"({a:.2f}, {d:.2f})" for a, d in found) + ")")


def cmd_spectrum(args):
    ref, items = all_inputs(args)
    plt, fig, ax = plt_figure(figsize=(12, 5), dpi=110)
    for label, x, fs, calls in items:
        f, db = mean_spectrum(x, fs, calls)
        keep = f < MAX_PLOT_HZ
        per = periodicity(x, fs, calls, ref.f0_hz)
        ax.plot(f[keep], db[keep], lw=1.0, label=f"{label}, periodicity {per:.2f}")
    ax.set_ylim(-60, 2)
    ax.set_xlabel("Hz")
    ax.set_ylabel("dB")
    ax.grid(alpha=0.3)
    ax.legend(fontsize=8, loc="upper right")
    save(plt, fig, f"spectrum-{args.preset}.png")
    if args.peaks:
        print_peaks(items[0], args.peaks, base_frequency(birdsynth.load_preset(args.preset)))


def print_peaks(item, count, f_base):
    """The highest local maxima of the smoothed reference spectrum, candidate formants."""
    _, x, fs, calls = item
    f, db = mean_spectrum(x, fs, calls)
    smooth = ndimage.uniform_filter1d(db, 9)
    idx, _ = signal.find_peaks(smooth, distance=max(int(150.0 / (f[1] - f[0])), 1))
    idx = [i for i in idx if 250.0 < f[i] < MAX_PLOT_HZ]
    for i in sorted(sorted(idx, key=lambda i: smooth[i])[-count:]):
        print(f"{f[i]:7.0f} Hz  {f[i] / f_base:6.3f} x base  {smooth[i]:6.1f} dB")


def cmd_body(args):
    ref, items = all_inputs(args)
    for label, x, fs, calls in items:
        lo, fill = body_stats(x, fs, calls, ref.f0_hz, args.low_band, args.mid_band)
        print(f"{label[:40]:40s} low {lo:+6.1f} dB   between-harmonic fill {fill:+6.1f} dB")


def cmd_periodicity(args):
    ref, items = all_inputs(args)
    for label, x, fs, calls in items:
        print(f"{label[:40]:40s} periodicity {periodicity(x, fs, calls, ref.f0_hz):.2f}")


def cmd_pitch(args):
    ref, items = all_inputs(args)
    plt, fig, axes = plt_figure(len(items), 1, figsize=(12, 2.6 * len(items)), dpi=110)
    for ax, (label, x, fs, calls) in zip(np.atleast_1d(axes), items, strict=True):
        med, wander, jitter, tracks = pitch_stats(x, fs, calls, ref.f0_hz)
        stats = f"f0 {med:6.1f} Hz  wander {wander:5.1f} ct  jitter {jitter:5.1f} ct"
        print(f"{label[:40]:40s} {stats}")
        for t, track in tracks:
            ax.plot(t, track, lw=0.8)
        ax.set_ylim(*ref.f0_hz)
        ax.set_title(label, fontsize=9)
        ax.set_ylabel("f0 (Hz)")
        ax.grid(alpha=0.3)
    np.atleast_1d(axes)[-1].set_xlabel("time in call (s)")
    save(plt, fig, f"pitch-{args.preset}.png")


def cmd_eq(args):
    ref, (label, xr, fsr) = reference_input(args)
    if not ref.eq_points_hz:
        raise SystemExit(f"no eq grid known for {args.preset}")
    score = copy.deepcopy(birdsynth.load_preset(args.preset))
    score["bird"].get("tract", {}).pop("eq", None)
    xs, fss = refdata.read_mono(render_score(score, f"{args.preset}-no-eq"))
    f, dr = mean_spectrum(xr, fsr, refdata.reference_calls(ref, xr, fsr))
    _, ds = mean_spectrum(xs, fss, refdata.detect_calls(xs, fss, ref.min_call_s))
    diff = ndimage.uniform_filter1d(dr - ds, 9)
    points = np.asarray(ref.eq_points_hz, dtype=float)
    gains = np.interp(points, f, diff)
    gains -= gains[0]
    f_base = base_frequency(score)
    eq = [[round(p / f_base, 3), round(float(g), 1)] for p, g in zip(points, gains, strict=True)]
    print(json.dumps(eq))
    plt, fig, ax = plt_figure(figsize=(12, 4.5), dpi=110)
    keep = f < MAX_PLOT_HZ
    ax.plot(f[keep], diff[keep] - np.interp(points[0], f, diff), lw=0.8, label="reference - render")
    ax.plot(points, gains, "o-", lw=1.2, label="eq points")
    ax.set_xlabel("Hz")
    ax.set_ylabel("dB")
    ax.grid(alpha=0.3)
    ax.legend(fontsize=8)
    save(plt, fig, f"eq-{args.preset}.png")


def band_arg(text):
    lo, hi = text.split(",")
    return float(lo), float(hi)


def parser():
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = p.add_subparsers(dest="command", required=True)
    sub.add_parser("ranges", help="list presets, recordings and confirmed ranges")

    def with_ref(name, help_text, synthetic=False):
        sp = sub.add_parser(name, help=help_text)
        sp.add_argument("--reference-dir", required=True, type=Path)
        sp.add_argument("--preset", default="crow-caw", choices=list(refdata.REFERENCES))
        if synthetic:
            sp.add_argument("wav", nargs="*", help="synthetic renders to compare")
            sp.add_argument("--render", action="store_true", help="also render the preset")
        return sp

    dec = sub.add_parser("decode", help="decode recordings into cache/")
    dec.add_argument("--reference-dir", required=True, type=Path)
    dec.add_argument("--preset", dest="presets", action="append", default=[])
    with_ref("segment", "detect calls in the confirmed ranges").add_argument(
        "--range-db", type=float, default=22.0
    )
    with_ref("spectrum", "mean spectrum of the calls", True).add_argument(
        "--peaks", type=int, default=0, help="print the N highest reference peaks"
    )
    body = with_ref("body", "low end and between-harmonic fill", True)
    body.add_argument("--low-band", type=band_arg, default=(200.0, 800.0))
    body.add_argument("--mid-band", type=band_arg, default=(1000.0, 3200.0))
    with_ref("periodicity", "autocorrelation periodicity", True)
    with_ref("pitch", "pitch contour, wander and jitter", True)
    with_ref("eq", "eq points: reference minus render without eq")
    return p


COMMANDS = {
    "ranges": cmd_ranges,
    "decode": cmd_decode,
    "segment": cmd_segment,
    "spectrum": cmd_spectrum,
    "body": cmd_body,
    "periodicity": cmd_periodicity,
    "pitch": cmd_pitch,
    "eq": cmd_eq,
}


def main(argv=None):
    args = parser().parse_args(argv)
    COMMANDS[args.command](args)


if __name__ == "__main__":
    main()
