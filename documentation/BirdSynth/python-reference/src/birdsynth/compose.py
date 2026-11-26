"""Turn a validated score into audio.

Stages:

1. ``expand``: flatten the sequence (repeat, group, timing, variation) into a
   list of events with absolute start times and modifiers.
2. Render each event at the internal (oversampled) rate into
   - the tract input (voiced sound, turbulence, hiss, breath),
   - a percussion bus (beak sounds, which bypass the vocal tract),
   - control tracks for the OEC resonance and the beak gape.
3. Run the tract (trachea, OEC, beak) over the whole tract input at once, so
   resonances ring on naturally across element boundaries.
4. Mix, downsample, apply the environment, normalize.
"""

import math
from dataclasses import dataclass, field

import numpy as np
from scipy import signal

from . import curves, dsp, environment, percussion, scaling, schema
from .sources import noise as noise_src
from .sources import syrinx, tonal
from .tract import beak as beak_tract
from .tract import eq as tract_eq
from .tract import formants, oec, trachea

DEFAULT_EFFORT = [[0.0, 0.0], [0.12, 1.0], [0.85, 1.0], [1.0, 0.0]]
DEFAULT_TONALITY = 0.7
DEFAULT_GAPE = {"hiss": 0.7, "breath": 0.3, "turbulent": 0.5}


@dataclass
class Event:
    spec: dict
    start: float
    duration: float
    pitch_mult: float = 1.0
    effort_mult: float = 1.0
    gain: float = 1.0
    hit_times: np.ndarray | None = None


@dataclass
class Result:
    audio: np.ndarray
    sample_rate: int
    bird: scaling.Bird
    events: list = field(default_factory=list)
    warnings: list = field(default_factory=list)

    @property
    def duration(self):
        return self.audio.shape[0] / self.sample_rate


class _Context:
    def __init__(self, score, bird, rng):
        self.score = score
        self.bird = bird
        self.rng = rng
        self.time_default = score["units"].get("time", "relative")
        self.pitch_default = score["units"].get("pitch", "relative")
        self.events = []

    def time_factor(self, item):
        unit = item.get("time_unit", self.time_default)
        return self.bird.time_scale if unit == "relative" else 1.0


# --------------------------------------------------------------------------
# 1. Timeline expansion


def _expand(items, start, ctx, mods):
    """Expand ``items`` sequentially from ``start``; returns the end time."""
    cursor = start
    end = start
    for item in items:
        tf = ctx.time_factor(item)
        if "at" in item:
            t0 = start + item["at"] * tf
        else:
            t0 = cursor + item.get("gap", 0.0) * tf
        t_end = _expand_one(item, t0, tf, ctx, mods)
        cursor = t_end
        end = max(end, t_end)
    return end


def _expand_one(item, t0, tf, ctx, mods):
    kind = item["type"]
    pitch_mult, effort_mult, dur_mult, gain = mods
    gain *= 10.0 ** (item.get("gain_db", 0.0) / 20.0)
    if kind in ("syllable", "noise", "silence"):
        dur = item["duration"] * tf * dur_mult
        if kind != "silence":
            ctx.events.append(Event(item, t0, dur, pitch_mult, effort_mult, gain))
        return t0 + dur
    if kind == "beak":
        count = item.get("count", percussion.KINDS[item["kind"]][4])
        dur = item.get("duration")
        dur = None if dur is None else dur * tf * dur_mult
        times = percussion.hit_times(
            item["kind"],
            count,
            dur,
            item.get("rate_hz"),
            item.get("jitter"),
            ctx.bird.time_scale if tf != 1.0 else 1.0,
            ctx.rng,
        )
        ev = Event(item, t0, float(times[-1]), pitch_mult, effort_mult, gain, times)
        ctx.events.append(ev)
        return t0 + float(times[-1]) + 0.02 * ctx.bird.time_scale
    if kind == "group":
        return _expand(item["body"], t0, ctx, (pitch_mult, effort_mult, dur_mult, gain))
    # repeat
    count = item["count"]
    interval = item.get("interval")
    jitter = item.get("jitter", 0.0)
    accel = item.get("accelerando", 1.0)
    step = item.get("pitch_step_semitones", 0.0)
    estep = item.get("effort_step", 1.0)
    vary = item.get("vary", {})
    rep_start = t0
    end = t0
    step_scale = 1.0
    for r in range(count):
        p = pitch_mult * 2.0 ** (r * step / 12.0)
        e = effort_mult * estep**r
        d = dur_mult
        if vary:
            p *= 2.0 ** (vary.get("pitch_semitones", 0.0) * ctx.rng.uniform(-1, 1) / 12.0)
            e *= 1.0 + vary.get("effort", 0.0) * ctx.rng.uniform(-1, 1)
            d *= 1.0 + vary.get("duration", 0.0) * ctx.rng.uniform(-1, 1)
        rep_end = _expand(item["body"], rep_start, ctx, (p, max(e, 0.0), max(d, 0.05), gain))
        end = max(end, rep_end)
        jit = 1.0 + jitter * ctx.rng.uniform(-1, 1)
        if interval is not None:
            rep_start = rep_start + interval * tf * step_scale * jit
        else:
            rep_start = rep_end + item.get("spacing", 0.0) * tf * step_scale * jit
        step_scale *= accel
    return end


# --------------------------------------------------------------------------
# 2. Element rendering


def _pitch_hz(spec, n, ctx, path):
    unit = curves.curve_unit(spec, ctx.pitch_default)
    values = curves.evaluate(spec, n, path)
    return values * ctx.bird.base_frequency_hz if unit == "relative" else values


def _modulate(mod, n, fs, tf):
    t = np.arange(n) / fs
    rate = mod["rate_hz"] / tf
    phase = rate * t + mod.get("phase", 0.0)
    return curves.periodic(mod.get("shape", "sine"), phase)


def _voice_arrays(syl, voice, n, fs, tf, ev, ctx, warnings, path):
    spec = {**{k: syl[k] for k in schema.VOICE_KEYS if k in syl}, **voice}
    f0 = _pitch_hz(spec.get("pitch", 1.0), n, ctx, f"{path}.pitch") * ev.pitch_mult
    if "fm" in spec:
        depth = spec["fm"].get("depth_semitones", 1.0)
        f0 = f0 * 2.0 ** (depth / 12.0 * _modulate(spec["fm"], n, fs, tf))
    effort = curves.evaluate(spec.get("effort", DEFAULT_EFFORT), n, f"{path}.effort")
    effort = effort * ev.effort_mult
    if "am" in spec:
        depth = spec["am"].get("depth", 1.0)
        effort = effort * (1.0 - depth * (0.5 - 0.5 * _modulate(spec["am"], n, fs, tf)))
    tonality = curves.evaluate(spec.get("tonality", DEFAULT_TONALITY), n, f"{path}.tonality")
    limit = ctx.nyquist_limit
    if f0.max() > limit:
        warnings.append(
            f"{path}: pitch up to {f0.max():.0f} Hz exceeds {limit:.0f} Hz "
            f"(0.45 x output sample rate); clamped. Raise format.sample_rate."
        )
        f0 = np.minimum(f0, limit)
    f0 = np.maximum(f0, 10.0)
    return {
        "f0": f0,
        "effort": effort,
        "tonality": tonality,
        "roughness": spec.get("roughness", ctx.bird.roughness),
        "gain": 10.0 ** (spec.get("gain_db", 0.0) / 20.0),
    }


def _render_syllable(ev, ctx, fs, rng, warnings, path):
    syl = ev.spec
    bird = ctx.bird
    tf = ctx.time_factor(syl)
    n = max(int(round(ev.duration * fs)), 2)
    voice_specs = syl.get("voices") or [{}]
    voices = [
        _voice_arrays(syl, v, n, fs, tf, ev, ctx, warnings, f"{path}.voices[{i}]")
        for i, v in enumerate(voice_specs)
    ]
    model = syl.get("model", bird.model)
    if model == "normal_form":
        outs = syrinx.render(
            voices,
            syl.get("coupling", bird.coupling),
            fs,
            rng,
            source=bird.source,
            roughness_bandwidth=bird.roughness_bandwidth,
        )
    else:
        outs = [
            tonal.render(
                v["f0"], v["effort"], v["tonality"], fs, rng, jitter=syl.get("jitter", 0.0)
            )
            for v in voices
        ]
    voiced = np.zeros(n)
    for v, y in zip(voices, outs, strict=True):
        voiced += v["gain"] * y
    effort_env = np.max([v["effort"] for v in voices], axis=0)
    turb = syl.get("turbulence", bird.turbulence)
    voiced += noise_src.turbulence(voiced, effort_env, turb, 1.5 * bird.base_frequency_hz, fs, rng)
    # Control tracks follow the louder voice.
    loud = np.argmax([v["effort"] * v["gain"] for v in voices], axis=0)
    f0_main = np.choose(loud, [v["f0"] for v in voices]) if len(voices) > 1 else voices[0]["f0"]
    if bird.oec_tracks_pitch:
        oec_track = f0_main * bird.oec_ratio
    else:
        oec_track = np.full(n, bird.oec_hz)
    if "gape" in syl:
        gape = curves.evaluate(syl["gape"], n, f"{path}.gape")
    elif bird.gape_tracks_pitch:
        gape = np.clip(0.35 + 0.45 * np.log2(f0_main / bird.base_frequency_hz), 0.05, 1.0)
    else:
        gape = np.full(n, bird.gape)
    return ev.gain * voiced, oec_track, gape


def _render_noise(ev, ctx, fs, rng, path):
    spec = ev.spec
    bird = ctx.bird
    n = max(int(round(ev.duration * fs)), 2)
    effort = curves.evaluate(spec.get("effort", DEFAULT_EFFORT), n, f"{path}.effort")
    y = noise_src.render(
        spec["kind"],
        effort * ev.effort_mult,
        bird.base_frequency_hz * ev.pitch_mult,
        fs,
        rng,
        spec.get("center"),
        spec.get("bandwidth"),
        spec.get("level"),
    )
    gape = curves.evaluate(spec.get("gape", DEFAULT_GAPE[spec["kind"]]), n, f"{path}.gape")
    return ev.gain * y, np.full(n, bird.oec_hz), gape


def _render_beak(ev, ctx, fs, rng):
    spec = ev.spec
    return (
        ev.gain
        * ev.effort_mult
        * percussion.render(
            ctx.bird,
            spec["kind"],
            fs,
            rng,
            ev.hit_times,
            spec.get("strength"),
            spec.get("pouch", 0.0),
        )
    )


def _place(buf, i0, y):
    i1 = min(i0 + len(y), len(buf))
    buf[i0:i1] += y[: i1 - i0]


def _write_track(track, i0, y):
    i1 = min(i0 + len(y), len(track))
    track[i0:i1] = y[: i1 - i0]


def _fill_track(track, rest):
    known = np.isfinite(track)
    if not known.any():
        return np.full(len(track), rest)
    idx = np.arange(len(track))
    return np.interp(idx, idx[known], track[known])


# --------------------------------------------------------------------------
# 3. and 4. Tract, mix, output


def render(score, seed=None, mass_kg=None, sample_rate=None):
    """Render a score (dict, validated or not). Returns a :class:`Result`."""
    score = schema.validate(score)
    if mass_kg is not None:
        score["bird"]["mass_kg"] = float(mass_kg)
    if sample_rate is not None:
        score["format"]["sample_rate"] = int(sample_rate)
    fmt = score["format"]
    fs_out = int(fmt.get("sample_rate", 48000))
    oversample = int(fmt.get("oversample", 4))
    fs = fs_out * oversample
    seed = score.get("seed", 0) if seed is None else seed
    seeds = np.random.SeedSequence(seed)
    timeline_seed, render_seed, env_seed = seeds.spawn(3)

    bird = scaling.resolve_bird(score["bird"], score["units"].get("pitch", "relative"))
    ctx = _Context(score, bird, np.random.default_rng(timeline_seed))
    ctx.nyquist_limit = 0.45 * fs_out
    end = _expand(score["sequence"], 0.0, ctx, (1.0, 1.0, 1.0, 1.0))
    warnings = []
    for hz, _, _ in bird.formants:
        if hz >= 0.45 * fs_out:
            warnings.append(f"bird.tract.formants: {hz:.0f} Hz is above 0.45 x output sample rate")

    tail = fmt.get("tail_s", 0.25 * max(bird.time_scale, 1.0))
    n_total = int(math.ceil((end + tail) * fs)) + 1
    src = np.zeros(n_total)
    perc = np.zeros(n_total)
    oec_track = np.full(n_total, np.nan)
    gape_track = np.full(n_total, np.nan)

    event_rngs = [np.random.default_rng(s) for s in render_seed.spawn(len(ctx.events))]
    for k, (ev, rng) in enumerate(zip(ctx.events, event_rngs, strict=True)):
        i0 = int(round(ev.start * fs))
        kind = ev.spec["type"]
        path = f"event[{k}]({ev.spec.get('label', kind)})"
        if kind == "syllable":
            y, o, g = _render_syllable(ev, ctx, fs, rng, warnings, path)
        elif kind == "noise":
            y, o, g = _render_noise(ev, ctx, fs, rng, path)
        else:
            _place(perc, i0, _render_beak(ev, ctx, fs, rng))
            continue
        _place(src, i0, y)
        _write_track(oec_track, i0, o)
        _write_track(gape_track, i0, g)

    gape_track = np.where(np.isfinite(gape_track), gape_track, bird.rest_gape)
    gape_track = dsp.smooth(gape_track, 0.008 * bird.time_scale, fs)
    oec_track = dsp.smooth(_fill_track(oec_track, bird.oec_hz), 0.004 * bird.time_scale, fs)

    y = trachea.process(
        src, bird.trachea_length_m, bird.trachea_reflection, bird.trachea_loss_hz, fs
    )
    y = oec.process(y, oec_track, bird.oec_q, bird.oec_mix, fs)
    y = formants.process(y, bird.formants, fs)
    y = beak_tract.process(
        y, gape_track, bird.beak_resonance_hz, bird.radiation, 0.15 * bird.beak_length_m, fs
    )
    y = tract_eq.process(y, bird.eq, fs)
    y = y + perc
    # Remove residual DC and sub-audio drift (below the bird's base frequency).
    hp = min(20.0, 0.3 * bird.base_frequency_hz)
    y = signal.sosfilt(signal.butter(2, hp / (0.5 * fs), btype="highpass", output="sos"), y)
    if oversample > 1:
        y = signal.resample_poly(y, 1, oversample)

    env = dict(score.get("environment", {}))
    env["channels"] = int(fmt.get("channels", 1))
    y = environment.apply(y, env, fs_out, np.random.default_rng(env_seed))
    if y.ndim == 1 and env["channels"] == 2:
        y = np.stack([y, y], axis=1)

    fade = min(int(0.005 * fs_out), y.shape[0])
    if fade > 0:
        ramp = np.linspace(1.0, 0.0, fade)
        y[-fade:] = (y[-fade:].T * ramp).T
    peak = float(np.max(np.abs(y))) if y.size else 0.0
    if not np.isfinite(peak):
        raise RuntimeError("rendering produced non-finite samples")
    norm = fmt.get("normalize_dbfs", -1.0)
    if norm is not None and peak > 0:
        y = y * (10.0 ** (norm / 20.0) / peak)
    elif peak > 1.0:
        warnings.append(f"output peaks at {peak:.2f}; it will clip")
    return Result(y, fs_out, bird, ctx.events, warnings)


def render_file(score_path, wav_path, **kwargs):
    from . import wavio

    score = schema.load(score_path)
    result = render(score, **kwargs)
    wavio.write(
        wav_path, result.audio, result.sample_rate, int(score["format"].get("bit_depth", 24))
    )
    return result
