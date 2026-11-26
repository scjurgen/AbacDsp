"""Reference recordings: which recording belongs to which preset, decoding, call lists.

Recordings are named by (German) species name, e.g. ``rabenkrahe.mp3``, and live in a
directory given on the command line. They, their decoded copies (``cache/``) and anything
derived from them (``out/``) are never committed.
"""

import shutil
import subprocess
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from birdsynth import analysis, wavio

HERE = Path(__file__).resolve().parent
CACHE_DIR = HERE / "cache"
OUT_DIR = HERE / "out"
DECODE_FS = 48000


@dataclass(frozen=True)
class Reference:
    """What is known about the recording a preset is compared with.

    ranges: sections confirmed by ear (one bird, no overlapping calls), in seconds.
    calls: (onset s, duration s) of single calls inside the ranges.
    f0_hz: search range of the fundamental for the pitch and periodicity measures.
    eq_points_hz: grid on which the ``eq`` command samples the correction curve.
    """

    stem: str
    ranges: tuple[tuple[float, float], ...] = ()
    calls: tuple[tuple[float, float], ...] = ()
    f0_hz: tuple[float, float] = (200.0, 900.0)
    min_call_s: float = 0.15
    eq_points_hz: tuple[float, ...] = ()


CROW = Reference(
    stem="rabenkrahe",
    ranges=((3.3, 4.7), (6.6, 7.4), (8.9, 12.1), (24.3, 28.3)),
    calls=(
        (3.36, 0.40),
        (4.11, 0.40),
        (6.66, 0.50),
        (8.93, 0.39),
        (9.74, 0.45),
        (10.65, 0.44),
        (11.53, 0.45),
        (24.44, 0.38),
        (25.18, 0.38),
        (25.95, 0.43),
        (26.76, 0.44),
        (27.61, 0.45),
    ),
    f0_hz=(220.0, 480.0),
    eq_points_hz=(2800, 3000, *range(3250, 5001, 250), *range(5500, 8001, 500), 9000, 10000),
)

REFERENCES = {
    "tiny-chip": Reference("wintergoldhahnchen"),
    "warbler-trill": Reference("fitis"),
    "two-voice-song": Reference("amsel"),
    "dove-coo": Reference("ringeltaube"),
    "owl-hoot": Reference("waldkauz"),
    "crow-caw": CROW,
    "goose-honk-and-hiss": Reference("graugans"),
    "crane-bugle": Reference("kranich"),
    "stork-clatter": Reference("weissstorch"),
    "nightingale": Reference("nachtigall"),
}


def find_recording(reference_dir, stem):
    for ext in (".wav", ".mp3", ".flac", ".ogg"):
        path = Path(reference_dir) / f"{stem}{ext}"
        if path.exists():
            return path
    return None


def decode(src, cache=CACHE_DIR, fs=DECODE_FS):
    """Decode ``src`` to a mono WAV at ``fs`` in ``cache``, peak at -1 dBFS; cached by mtime."""
    cache.mkdir(parents=True, exist_ok=True)
    dst = cache / f"{src.stem}.wav"
    if dst.exists() and dst.stat().st_mtime >= src.stat().st_mtime:
        return dst
    if src.suffix.lower() == ".wav":
        shutil.copyfile(src, dst)
    elif shutil.which("sox"):
        cmd = ["sox", str(src), "-r", str(fs), "-c", "1", "-b", "16", str(dst), "gain", "-n", "-1"]
        subprocess.run(cmd, check=True, capture_output=True)
    elif shutil.which("ffmpeg"):
        cmd = ["ffmpeg", "-y", "-loglevel", "error", "-i", str(src), "-ac", "1"]
        subprocess.run([*cmd, "-ar", str(fs), str(dst)], check=True)
    else:
        raise SystemExit(f"need sox or ffmpeg to decode {src}")
    return dst


def read_mono(path):
    x, fs = wavio.read(path)
    return (x.mean(axis=1) if x.ndim > 1 else x), fs


def load_recording(reference_dir, preset):
    """Return ``(reference, x, fs, path)`` of the decoded recording for ``preset``."""
    ref = REFERENCES.get(preset)
    if ref is None:
        raise SystemExit(f"no reference recording is known for preset {preset!r}")
    src = find_recording(reference_dir, ref.stem)
    if src is None:
        raise SystemExit(f"{ref.stem}.(wav|mp3|flac|ogg) not found in {reference_dir}")
    x, fs = read_mono(decode(src))
    return ref, x, fs, src


def detect_calls(x, fs, min_call_s, range_db=22.0, offset_s=0.0):
    """Calls as ``(onset s, duration s)``: segments longer than ``min_call_s``."""
    on, off, _, _ = analysis.segment(x, fs, range_db=range_db)
    return [(offset_s + a, b - a) for a, b in zip(on, off, strict=True) if b - a > min_call_s]


def reference_calls(ref, x, fs):
    """The confirmed calls, else calls detected in the ranges, else in the whole file."""
    if ref.calls:
        return list(ref.calls)
    if not ref.ranges:
        return detect_calls(x, fs, ref.min_call_s)
    calls = []
    for t0, t1 in ref.ranges:
        calls += detect_calls(x[int(t0 * fs) : int(t1 * fs)], fs, ref.min_call_s, offset_s=t0)
    return calls


def cut_ranges(x, fs, ranges, gap_s=0.3):
    """Concatenate the ranges, separated by ``gap_s`` of silence."""
    gap = np.zeros(int(gap_s * fs))
    parts = []
    for t0, t1 in ranges:
        parts += [x[int(t0 * fs) : int(t1 * fs)], gap]
    return np.concatenate(parts[:-1])


def parse_ranges(text):
    """``"3.3-4.7,6.6-7.4"`` -> ``[(3.3, 4.7), (6.6, 7.4)]``."""
    ranges = []
    for part in text.split(","):
        a, b = part.split("-")
        ranges.append((float(a), float(b)))
    return ranges
