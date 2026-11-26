"""Command line interface: ``birdsynth render|presets|render-presets|spectrogram``."""

import argparse
import sys
import time
from pathlib import Path

from . import compose, presets, scaling, schema, wavio


def _score_path(arg):
    path = Path(arg)
    if path.exists():
        return path
    if arg in presets.preset_names():
        return presets.preset_path(arg)
    raise SystemExit(
        f"error: '{arg}' is neither a file nor a preset "
        f"(available: {', '.join(presets.preset_names())})"
    )


def _render_one(score_path, out_path, args):
    score = schema.load(score_path)
    t0 = time.perf_counter()
    result = compose.render(
        score, seed=args.seed, mass_kg=args.mass_kg, sample_rate=args.sample_rate
    )
    elapsed = time.perf_counter() - t0
    bits = int(score["format"].get("bit_depth", 24))
    wavio.write(out_path, result.audio, result.sample_rate, bits)
    for w in result.warnings:
        print(f"warning: {w}", file=sys.stderr)
    print(
        f"{out_path}: {result.duration:.2f} s, {result.sample_rate} Hz, "
        f"{len(result.events)} events, rendered in {elapsed:.1f} s"
    )
    if args.verbose:
        print("  " + scaling.describe(result.bird))
    if getattr(args, "spectrogram", None):
        from . import plot

        plot.spectrogram_png(out_path, args.spectrogram)
        print(f"  spectrogram: {args.spectrogram}")
    return result


def cmd_render(args):
    score_path = _score_path(args.score)
    out = Path(args.output) if args.output else Path("out") / f"{score_path.stem}.wav"
    try:
        _render_one(score_path, out, args)
    except schema.ScoreError as exc:
        raise SystemExit(f"error: {exc}") from None


def cmd_presets(args):
    for name in presets.preset_names():
        desc = presets.load_preset(name).get("description", "")
        print(f"{name:22s} {desc}")


def cmd_render_presets(args):
    out_dir = Path(args.output)
    for name in presets.preset_names():
        out = out_dir / f"{name}.wav"
        _render_one(presets.preset_path(name), out, args)
        if args.spectrograms:
            from . import plot

            png = out.with_suffix(".png")
            plot.spectrogram_png(out, png, title=name)


def cmd_spectrogram(args):
    from . import plot

    out = args.output or str(Path(args.wav).with_suffix(".png"))
    plot.spectrogram_png(args.wav, out, max_freq=args.max_freq)
    print(out)


def build_parser():
    p = argparse.ArgumentParser(prog="birdsynth", description=__doc__)
    sub = p.add_subparsers(dest="command", required=True)

    def common(sp):
        sp.add_argument("--seed", type=int, default=None, help="override the score seed")
        sp.add_argument("--mass-kg", type=float, default=None, help="override bird.mass_kg")
        sp.add_argument("--sample-rate", type=int, default=None, help="override format.sample_rate")
        sp.add_argument(
            "-v", "--verbose", action="store_true", help="print the derived bird parameters"
        )

    r = sub.add_parser("render", help="render a score file or preset to WAV")
    r.add_argument("score", help="path to a JSON score or a preset name")
    r.add_argument("-o", "--output", help="output WAV (default out/<name>.wav)")
    r.add_argument("--spectrogram", help="also write a spectrogram PNG to this path")
    common(r)
    r.set_defaults(func=cmd_render)

    ls = sub.add_parser("presets", help="list bundled presets")
    ls.set_defaults(func=cmd_presets)

    rp = sub.add_parser("render-presets", help="render all presets")
    rp.add_argument("-o", "--output", default="out/presets", help="output directory")
    rp.add_argument("--spectrograms", action="store_true", help="also write PNG spectrograms")
    common(rp)
    rp.set_defaults(func=cmd_render_presets)

    sg = sub.add_parser("spectrogram", help="write a spectrogram PNG of a WAV file")
    sg.add_argument("wav")
    sg.add_argument("-o", "--output")
    sg.add_argument("--max-freq", type=float, default=None)
    sg.set_defaults(func=cmd_spectrogram)
    return p


def main(argv=None):
    args = build_parser().parse_args(argv)
    args.func(args)


if __name__ == "__main__":
    main()
