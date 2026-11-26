"""Generate the verification report: charts and numbers against theory.

Usage:
    python tools/make_verification.py [--out docs/verification]

Writes PNG charts and ``README.md`` with measured values. Everything is
computed from the library itself; no external recordings are used here (see
``../reference-analysis/compare_reference.py`` for that, its output is not committed).
"""

import argparse
from pathlib import Path

import matplotlib
import matplotlib.ticker

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402

import birdsynth  # noqa: E402
from birdsynth import analysis, environment, scaling  # noqa: E402
from birdsynth.plot import spectrogram_data  # noqa: E402
from birdsynth.sources import syrinx  # noqa: E402
from birdsynth.tract import formants, trachea  # noqa: E402

BLUE, ORANGE, AQUA = "#257de0", "#f47230", "#00b894"
TEXT, TEXT2, GRID = "#191919", "#666666", "#e6e6e6"

plt.rcParams.update(
    {
        "font.family": ["Inter", "DejaVu Sans"],
        "font.size": 9,
        "text.color": TEXT,
        "axes.labelcolor": TEXT2,
        "axes.edgecolor": "#bbbbbb",
        "xtick.color": TEXT2,
        "ytick.color": TEXT2,
        "axes.grid": True,
        "grid.color": GRID,
        "grid.linewidth": 0.6,
        "axes.spines.top": False,
        "axes.spines.right": False,
        "lines.linewidth": 2.0,
        "legend.frameon": False,
    }
)

TONE = {
    "bird": {"syrinx": {"turbulence": 0.0}},
    "sequence": [{"type": "syllable", "duration": 0.3, "pitch": 1.0, "tonality": 0.95}],
}


def chart_scaling(out):
    masses = np.geomspace(0.002, 1000.0, 200)
    probe = [0.003, 0.02, 0.2, 2.0, 20.0, 200.0]
    rows = []
    for m in probe:
        r = birdsynth.render(TONE, mass_kg=m, sample_rate=96000)
        f0 = r.bird.base_frequency_hz
        _, track = analysis.pitch_track(
            r.audio, r.sample_rate, f0 / 1.6, f0 * 1.6, frame_s=max(0.02, 6 / f0)
        )
        on, off, _, _ = analysis.segment(r.audio, r.sample_rate)
        rows.append(
            (m, f0, float(np.nanmedian(track)), 0.3 * r.bird.time_scale, float(off[-1] - on[0]))
        )
    rows = np.array(rows)
    fig, axes = plt.subplots(1, 2, figsize=(10, 3.8), dpi=130)
    ax = axes[0]
    ax.loglog(
        masses, scaling.base_frequency(masses), color=BLUE, label="law f = 4 kHz (M/20 g)^-0.4"
    )
    ax.loglog(
        rows[:, 0],
        rows[:, 2],
        "o",
        ms=7,
        color=ORANGE,
        mec="white",
        mew=1.5,
        label="measured in rendered output",
    )
    ax.set_xlabel("body mass (kg)")
    ax.set_ylabel("base frequency (Hz)")
    ax.set_title("Pitch follows body mass", loc="left", fontsize=10)
    ax.legend(loc="upper right")
    ax = axes[1]
    ax.loglog(masses, 0.3 * scaling.time_scale(masses), color=BLUE, label="law 0.3 s (M/20 g)^0.2")
    ax.loglog(
        rows[:, 0],
        rows[:, 4],
        "o",
        ms=7,
        color=ORANGE,
        mec="white",
        mew=1.5,
        label="measured element length",
    )
    ax.set_xlabel("body mass (kg)")
    ax.set_ylabel("duration of a 0.3 relative syllable (s)")
    ax.set_title("Time scale follows body mass", loc="left", fontsize=10)
    ax.yaxis.set_major_formatter(matplotlib.ticker.FormatStrFormatter("%g"))
    ax.yaxis.set_minor_formatter(matplotlib.ticker.NullFormatter())
    ax.set_yticks([0.2, 0.5, 1.0, 2.0])
    ax.legend(loc="upper left")
    fig.tight_layout()
    fig.savefig(out / "scaling.png")
    plt.close(fig)
    return rows


def chart_syrinx_map(out):
    alphas = np.linspace(-0.1, 0.6, 57)
    betas = np.linspace(-0.45, 0.65, 45)
    harm = np.full((len(betas), len(alphas)), np.nan)
    for i, b in enumerate(betas):
        for j, a in enumerate(alphas):
            n = 30000
            x = syrinx._simulate_const(float(a), float(b), 0.01, n, 0.01, 0.0)
            if np.isnan(x).any():
                continue
            tail = x[n // 2 :] - x[n // 2 :].mean()
            if tail.max() - tail.min() < 0.02:
                continue
            spec = np.abs(np.fft.rfft(tail * np.hanning(len(tail)))) ** 2
            k0 = int(np.argmax(spec[1:])) + 1
            harm[i, j] = spec[int(1.5 * k0) :].sum() / spec.sum()
    cal = syrinx.calibration()
    t = np.linspace(0, 1, 50)
    fig, ax = plt.subplots(figsize=(7.5, 4.6), dpi=130)
    mesh = ax.pcolormesh(alphas, betas, harm, cmap="Blues", vmin=0, vmax=0.8, shading="auto")
    cb = fig.colorbar(mesh, ax=ax)
    cb.set_label("energy fraction above the fundamental")
    ax.plot(
        cal.alpha_on(t),
        syrinx.beta_of(t),
        color=TEXT,
        lw=1.2,
        ls="--",
        label="onset threshold (measured)",
    )
    ax.plot(
        syrinx.alpha_of(1.0, cal.alpha_on(t)),
        syrinx.beta_of(t),
        color=ORANGE,
        label="tonality path at effort 1",
    )
    ax.annotate("Hopf side: tonal", (0.25, 0.5), color=TEXT, fontsize=8)
    ax.annotate("saddle-node side:\nharmonic-rich, pulsed", (0.48, -0.32), color=TEXT, fontsize=8)
    ax.annotate("no oscillation", (-0.08, 0.0), color=TEXT2, fontsize=8)
    ax.set_xlabel(r"$\alpha$ (air sac pressure)")
    ax.set_ylabel(r"$\beta$ (labial tension)")
    ax.set_title("Syrinx normal form: where it sounds and how rich it is", loc="left", fontsize=10)
    ax.legend(loc="lower left", fontsize=8)
    fig.tight_layout()
    fig.savefig(out / "syrinx_map.png")
    plt.close(fig)


def chart_pitch(out):
    fs = 192000
    f0s = np.geomspace(200.0, 16000.0, 13)
    series = {}
    for ton, color in ((0.2, BLUE), (0.5, ORANGE), (0.9, AQUA)):
        errs = []
        for f0 in f0s:
            n = int(0.25 * fs)
            v = {"f0": np.full(n, f0), "effort": np.ones(n), "tonality": np.full(n, ton)}
            y = syrinx.render([v], 0.0, fs, np.random.default_rng(0))[0][int(0.05 * fs) :]
            _, tr = analysis.pitch_track(y, fs, f0 / 1.6, f0 * 1.6, frame_s=max(0.01, 8 / f0))
            errs.append(100.0 * (np.nanmedian(tr) / f0 - 1.0))
        series[ton] = (np.array(errs), color)
    fig, ax = plt.subplots(figsize=(7.5, 3.4), dpi=130)
    ax.axhspan(-1, 1, color=GRID, alpha=0.7, lw=0)
    for ton, (errs, color) in series.items():
        ax.semilogx(f0s, errs, "-o", ms=5, color=color, label=f"tonality {ton}")
    ax.set_ylim(-1.5, 1.5)
    ax.set_xlabel("requested f0 (Hz)")
    ax.set_ylabel("pitch error (%)")
    ax.set_title(
        "Time-warped pitch control: error stays inside +-1 % (shaded)", loc="left", fontsize=10
    )
    ax.legend(loc="upper left", ncol=3)
    fig.tight_layout()
    fig.savefig(out / "syrinx_pitch.png")
    plt.close(fig)
    return f0s, series


def chart_trachea(out):
    fs = 192000
    fig, axes = plt.subplots(1, 2, figsize=(10, 3.4), dpi=130)
    peaks = []
    for ax, length in zip(axes, (0.036, 0.3), strict=True):
        imp = np.zeros(fs)
        imp[0] = 1.0
        y = trachea.process(imp, length, 0.8, 20000.0, fs)
        spec = 20 * np.log10(np.abs(np.fft.rfft(y)) + 1e-12)
        f = np.fft.rfftfreq(fs, 1 / fs)
        fmax = 12000 if length < 0.1 else 2500
        keep = (f > 20) & (f < fmax)
        ax.plot(f[keep], spec[keep], color=BLUE, label="model response")
        for k, ft in enumerate(trachea.resonances(length, 12)):
            if ft < fmax:
                ax.axvline(
                    ft, color=ORANGE, lw=1.0, ls="--", label="(2n-1) c / 4L" if k == 0 else None
                )
                band = (f > 0.8 * ft) & (f < 1.2 * ft)
                peaks.append((length, ft, f[band][np.argmax(spec[band])]))
        ax.set_title(f"trachea {length * 100:.1f} cm", loc="left", fontsize=10)
        ax.set_xlabel("frequency (Hz)")
        ax.set_ylabel("gain (dB)")
        ax.legend(loc="lower left", fontsize=8)
    fig.tight_layout()
    fig.savefig(out / "trachea.png")
    plt.close(fig)
    return peaks


def chart_source_and_formants(out):
    fs = 192000
    n = int(0.3 * fs)
    voice = {"f0": np.full(n, 400.0), "effort": np.ones(n), "tonality": np.full(n, 0.2)}
    fig, axes = plt.subplots(1, 2, figsize=(10, 3.4), dpi=130)
    ax = axes[0]
    harmonics = np.arange(1, 25)
    for src, color in (("position", BLUE), ("velocity", ORANGE)):
        y = syrinx.render([voice], 0.0, fs, np.random.default_rng(0), source=src)[0]
        y = y[int(0.05 * fs) :]
        spec = np.abs(np.fft.rfft(y * np.hanning(len(y))))
        f = np.fft.rfftfreq(len(y), 1 / fs)
        levels = np.array(
            [spec[(f > (k - 0.3) * 400.0) & (f < (k + 0.3) * 400.0)].max() for k in harmonics]
        )
        db = 20 * np.log10(levels / levels.max())
        ax.plot(harmonics * 400.0, db, "-o", ms=5, color=color, label=src)
    ax.set_ylim(-90, 3)
    ax.set_xlabel("harmonic frequency (Hz)")
    ax.set_ylabel("harmonic level (dB)")
    ax.set_title("Syrinx source harmonics, 400 Hz, tonality 0.2", loc="left", fontsize=10)
    ax.legend(loc="upper right")
    ax = axes[1]
    crow = birdsynth.render(birdsynth.load_preset("crow-caw")).bird.formants
    imp = np.zeros(fs // 4)
    imp[0] = 1.0
    y = formants.process(imp, crow, fs)
    spec = 20 * np.log10(np.abs(np.fft.rfft(y)) + 1e-12)
    f = np.fft.rfftfreq(len(y), 1 / fs)
    keep = (f > 100) & (f < 10000)
    ax.plot(f[keep], spec[keep], color=BLUE, label="formant bank response")
    ax.plot(
        [hz for hz, _, _ in crow],
        [g for _, _, g in crow],
        "o",
        ms=7,
        color=ORANGE,
        mec="white",
        mew=1.5,
        label="specified center and gain",
    )
    ax.set_ylim(-45, 6)
    ax.set_xlabel("frequency (Hz)")
    ax.set_ylabel("gain (dB)")
    ax.set_title("Crow preset formants", loc="left", fontsize=10)
    ax.legend(loc="lower right", fontsize=8)
    fig.tight_layout()
    fig.savefig(out / "source_formants.png")
    plt.close(fig)
    return crow


ISO_TABLE = {63: 0.1, 125: 0.3, 250: 1.1, 500: 2.8, 1000: 5.0, 2000: 9.0, 4000: 22.9, 8000: 76.6}


def chart_absorption(out):
    f = np.geomspace(50, 20000, 300)
    fig, ax = plt.subplots(figsize=(7.5, 3.4), dpi=130)
    ax.loglog(
        f,
        environment.absorption_db_per_m(f, 20, 70) * 1000,
        color=BLUE,
        label="ISO 9613-1 formula, 20 degrees C, 70 % RH",
    )
    ax.loglog(
        list(ISO_TABLE),
        list(ISO_TABLE.values()),
        "o",
        ms=7,
        color=ORANGE,
        mec="white",
        mew=1.5,
        label="ISO 9613-2 Table 2 (octave bands)",
    )
    ax.set_xlabel("frequency (Hz)")
    ax.set_ylabel("absorption (dB/km)")
    ax.set_title("Atmospheric absorption used for distance", loc="left", fontsize=10)
    ax.legend(loc="upper left")
    fig.tight_layout()
    fig.savefig(out / "absorption.png")
    plt.close(fig)


def chart_presets(out):
    names = birdsynth.preset_names()
    fig, axes = plt.subplots(len(names), 1, figsize=(10, 1.7 * len(names)), dpi=110)
    durations = {}
    for ax, name in zip(axes, names, strict=True):
        r = birdsynth.render(birdsynth.load_preset(name))
        durations[name] = (r.duration, r.bird)
        fmax = 14000 if r.bird.base_frequency_hz > 1500 else 6000
        if r.bird.base_frequency_hz < 200:
            fmax = 2000
        f, t, db = spectrogram_data(
            r.audio, r.sample_rate, max_freq=fmax, window_s=0.008 if fmax > 3000 else 0.03
        )
        ax.pcolormesh(t, f / 1000, db, vmin=-70, vmax=0, cmap="Blues", shading="auto")
        ax.set_title(name, loc="left", fontsize=9)
        ax.set_ylabel("kHz")
        ax.grid(False)
    axes[-1].set_xlabel("time (s)")
    fig.tight_layout()
    fig.savefig(out / "presets.png")
    plt.close(fig)
    return durations


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--out", default=Path("docs/verification"), type=Path)
    args = p.parse_args(argv)
    out = args.out
    out.mkdir(parents=True, exist_ok=True)
    rows = chart_scaling(out)
    chart_syrinx_map(out)
    f0s, series = chart_pitch(out)
    peaks = chart_trachea(out)
    crow_formants = chart_source_and_formants(out)
    chart_absorption(out)
    durations = chart_presets(out)

    lines = (out / "README.template.md").read_text()
    scale_tab = "\n".join(
        f"| {m:g} | {f0:.1f} | {meas:.1f} | {100 * (meas / f0 - 1):+.2f} | {ts:.3f} | {span:.3f} |"
        for m, f0, meas, ts, span in rows
    )
    worst = max(abs(e) for errs, _ in series.values() for e in errs)
    trachea_tab = "\n".join(
        f"| {length * 100:.1f} | {ft:.0f} | {fp:.0f} | {100 * (fp / ft - 1):+.2f} |"
        for length, ft, fp in peaks[:8]
    )
    iso_tab = "\n".join(
        f"| {fq} | {v:.1f} | {environment.absorption_db_per_m(fq, 20, 70) * 1000:.2f} |"
        for fq, v in ISO_TABLE.items()
    )
    preset_tab = "\n".join(
        f"| {n} | {b.mass_kg:g} | {b.base_frequency_hz:.0f} | {b.time_scale:.2f} | "
        f"{b.trachea_length_m * 100:.1f} | {d:.1f} |"
        for n, (d, b) in durations.items()
    )
    text = (
        lines.replace("{{SCALING_TABLE}}", scale_tab)
        .replace("{{PITCH_WORST}}", f"{worst:.2f}")
        .replace("{{TRACHEA_TABLE}}", trachea_tab)
        .replace("{{ISO_TABLE}}", iso_tab)
        .replace("{{PRESET_TABLE}}", preset_tab)
        .replace("{{CROW_FORMANTS}}", ", ".join(f"{hz:.0f} Hz" for hz, _, _ in crow_formants))
    )
    (out / "README.md").write_text(text)
    print(f"wrote {out}/README.md and charts")


if __name__ == "__main__":
    main()
