"""Compare the C++ birdsynth sources and percussion (SourcesExplore) with the Python reference.

Usage: python compare_sources.py DATA_DIR WAVEFORMS.png SPECTRA.png

Syllables without turbulence and roughness are deterministic and compared sample by sample,
with their OEC and gape tracks. Noisy elements and beak sounds are rendered 20 times on each
side and compared by their mean spectrum (Welch, 32768 points, smoothed over a sixth of an
octave), where it lies within 40 dB of its peak, from 200 Hz to 20 kHz. A single clap varies a
lot from hit to hit, so it is rendered 200 times.
"""

import copy
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
from birdsynth import compose, load_preset, percussion, scaling, schema  # noqa: E402
from scipy import signal  # noqa: E402

FS = 192000
RUNS = 20


def preset_syllables():
    crow = load_preset("crow-caw")
    song = load_preset("two-voice-song")
    return crow["library"]["caw"], song["sequence"][1], song["sequence"][3]


def context(bird_spec, seed=0):
    score = schema.validate({"bird": bird_spec, "sequence": [{"type": "silence", "duration": 1}]})
    bird = scaling.resolve_bird(score["bird"])
    ctx = compose._Context(score, bird, np.random.default_rng(seed))
    ctx.nyquist_limit = 0.45 * 48000
    return ctx


def render_syllable(spec, bird_spec, seed):
    ctx = context(bird_spec)
    spec = {**spec, "type": "syllable"}
    duration = spec["duration"] * ctx.time_factor(spec)
    ev = compose.Event(spec, 0.0, duration)
    rng = np.random.default_rng(seed)
    return compose._render_syllable(ev, ctx, FS, rng, [], "compare")


def quiet(bird_spec):
    spec = copy.deepcopy(bird_spec)
    spec.setdefault("syrinx", {}).update({"turbulence": 0.0, "roughness": 0.0})
    return spec


def deterministic_cases():
    caw, am, two = preset_syllables()
    crow_bird = load_preset("crow-caw")["bird"]
    song_bird = load_preset("two-voice-song")["bird"]
    return {
        "caw": (caw, quiet(crow_bird)),
        "am": (am, quiet(song_bird)),
        "two": ({**two, "turbulence": 0.0}, quiet(song_bird)),
    }


def python_noisy(name):
    caw, _, two = preset_syllables()
    parts = []
    for run in range(10 * RUNS if name == "clap" else RUNS):
        rng = np.random.default_rng(run + 1)
        if name == "caw_noisy":
            parts.append(render_syllable(caw, load_preset("crow-caw")["bird"], run + 1)[0])
        elif name == "two_noisy":
            song_bird = quiet(load_preset("two-voice-song")["bird"])
            parts.append(render_syllable(two, song_bird, run + 1)[0])
        elif name == "hiss":
            ctx = context({"mass_kg": 3.3})
            spec = {"type": "noise", "kind": "hiss", "duration": 0.45}
            ev = compose.Event(spec, 0.0, 0.45 * ctx.bird.time_scale)
            parts.append(compose._render_noise(ev, ctx, FS, rng, "compare")[0])
        elif name == "clap":
            bird = scaling.resolve_bird({"mass_kg": 0.5})
            times = percussion.hit_times("clap", 1, None, None, None, 1.0, rng)
            parts.append(percussion.render(bird, "clap", FS, rng, times))
        else:
            stork = {"mass_kg": 3.5, "beak": {"length_m": 0.19, "mode_hz": 1700}}
            bird = scaling.resolve_bird(stork)
            times = percussion.hit_times("clatter", 12, None, [13, 6], None, 1.0, rng)
            parts.append(percussion.render(bird, "clatter", FS, rng, times, None, 0.3))
    return np.concatenate(parts)


def smoothed_db(x):
    f, p = signal.welch(x, FS, nperseg=32768)
    bands = np.geomspace(200.0, 24000.0, 120)
    smooth = np.array([p[(f >= b / 2 ** (1 / 12)) & (f < b * 2 ** (1 / 12))].mean() for b in bands])
    db = 10.0 * np.log10(smooth + 1e-30)
    return bands, db - db.max()


def waveforms(data, out):
    fig, axes = plt.subplots(3, 3, figsize=(16, 9), dpi=110)
    for row, (name, (spec, bird)) in zip(axes, deterministic_cases().items(), strict=True):
        y, oec, gape = render_syllable(spec, bird, 1)
        cpp = np.fromfile(data / f"src_{name}.f32", dtype=np.float32)
        cpp_oec = np.fromfile(data / f"src_{name}_oec.f32", dtype=np.float32)
        cpp_gape = np.fromfile(data / f"src_{name}_gape.f32", dtype=np.float32)
        n = min(len(y), len(cpp))
        diff = float(np.max(np.abs(y[:n] - cpp[:n])))
        oec_diff = float(np.max(np.abs(oec[:n] - cpp_oec[:n]) / oec[:n]))
        gape_diff = float(np.max(np.abs(gape[:n] - cpp_gape[:n])))
        print(
            f"{name:5s} length {len(cpp)} / {len(y)}, signal difference {diff:.1e} of peak "
            f"{np.max(np.abs(y)):.3f}, OEC {oec_diff:.1e} relative, gape {gape_diff:.1e}"
        )
        window = slice(n // 2, n // 2 + int(0.01 * FS))
        t = np.arange(n)[window] / FS * 1000.0
        row[0].plot(t, y[window], lw=2.5, color="#bbbbbb", label="Python")
        row[0].plot(t, cpp[window], lw=0.9, color="#c0392b", label="C++")
        row[0].set_title(f"{name}: 10 ms in the middle, largest difference {diff:.1e}", fontsize=9)
        row[1].plot(np.arange(n) / FS, oec[:n], lw=2.5, color="#bbbbbb")
        row[1].plot(np.arange(n) / FS, cpp_oec[:n], lw=0.9, color="#c0392b")
        row[1].set_title(f"{name}: OEC track (Hz)", fontsize=9)
        row[2].plot(np.arange(n) / FS, gape[:n], lw=2.5, color="#bbbbbb")
        row[2].plot(np.arange(n) / FS, cpp_gape[:n], lw=0.9, color="#c0392b")
        row[2].set_title(f"{name}: gape track", fontsize=9)
        for ax in row:
            ax.grid(alpha=0.3)
    axes[0, 0].legend(fontsize=8)
    axes[-1, 0].set_xlabel("ms")
    axes[-1, 1].set_xlabel("s")
    axes[-1, 2].set_xlabel("s")
    fig.tight_layout()
    fig.savefig(out)
    print(out)


def spectra(data, out):
    names = ["caw_noisy", "two_noisy", "hiss", "clap", "clatter"]
    titles = {
        "caw_noisy": "crow caw with turbulence and roughness",
        "two_noisy": "two halves with turbulence",
        "hiss": "hiss (3.3 kg bird)",
        "clap": "beak clap (0.5 kg bird), 200 renders",
        "clatter": "stork clatter with pouch",
    }
    fig, axes = plt.subplots(len(names), 1, figsize=(12, 3.2 * len(names)), dpi=110)
    for ax, name in zip(axes, names, strict=True):
        bands, ref = smoothed_db(python_noisy(name))
        _, cpp = smoothed_db(np.fromfile(data / f"src_{name}.f32", dtype=np.float32))
        band = (bands >= 200.0) & (bands <= 20000.0) & (ref > -40.0)
        diff = float(np.max(np.abs(cpp - ref)[band]))
        print(f"{name:9s} mean spectrum difference {diff:.1f} dB")
        ax.semilogx(bands, ref, lw=2.5, color="#bbbbbb", label="Python, 20 renders")
        ax.semilogx(bands, cpp, lw=0.9, color="#c0392b", label="C++, 20 renders")
        ax.set_ylim(-60, 3)
        ax.set_title(f"{titles[name]}: largest difference {diff:.1f} dB", fontsize=9)
        ax.set_ylabel("dB")
        ax.grid(alpha=0.3, which="both")
    axes[0].legend(fontsize=8)
    axes[-1].set_xlabel("Hz")
    fig.tight_layout()
    fig.savefig(out)
    print(out)


def main(argv):
    data = Path(argv[1])
    waveforms(data, argv[2])
    spectra(data, argv[3])


if __name__ == "__main__":
    main(sys.argv)
