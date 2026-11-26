"""Acoustic features for verification and for comparison with real recordings.

The features are deliberately simple and robust to background noise:

- elements: contiguous runs of frames above an adaptive level threshold
  (noise floor + margin, at most ``range_db`` below the loud frames),
- per element: duration; between elements: onset to onset interval,
- per active frame: peak frequency, spectral centroid, 5 to 95 % energy band,
  spectral flatness (0: pure tone, 1: white noise).

All statistics are medians or percentiles over the analysed span.
"""

import numpy as np
from scipy import signal


def _frames(x, n, hop):
    count = 1 + max(len(x) - n, 0) // hop
    idx = np.arange(n)[None, :] + hop * np.arange(count)[:, None]
    return x[idx]


def segment(x, fs, frame_s=0.005, range_db=30.0, margin_db=12.0, min_gap_s=0.012, min_len_s=0.008):
    """Return ``(onsets_s, offsets_s, active_mask, frame_times)``."""
    n = max(int(frame_s * fs), 16)
    hop = n // 2
    fr = _frames(x, n, hop)
    level = 10.0 * np.log10(np.mean(fr**2, axis=1) + 1e-20)
    loud = np.percentile(level, 99.5)
    floor = np.percentile(level, 10)
    thr = max(floor + margin_db, loud - range_db)
    active = level > thr
    times = (np.arange(len(level)) * hop + n / 2) / fs
    # Merge short gaps and drop very short blips.
    edges = np.diff(np.concatenate([[0], active.astype(int), [0]]))
    on = np.nonzero(edges == 1)[0]
    off = np.nonzero(edges == -1)[0]
    gap = int(min_gap_s * fs / hop)
    keep_on, keep_off = [], []
    for a, b in zip(on, off, strict=True):
        if keep_off and a - keep_off[-1] <= gap:
            keep_off[-1] = b
        else:
            keep_on.append(a)
            keep_off.append(b)
    min_len = int(min_len_s * fs / hop)
    segs = [(a, b) for a, b in zip(keep_on, keep_off, strict=True) if b - a >= max(min_len, 1)]
    mask = np.zeros(len(level), dtype=bool)
    for a, b in segs:
        mask[a:b] = True
    onsets = np.array([a * hop / fs for a, _ in segs])
    offsets = np.array([b * hop / fs for _, b in segs])
    return onsets, offsets, mask, times


def features(x, fs, highpass_hz=150.0, max_freq=None):
    """Compute the feature dictionary for a mono or stereo signal."""
    x = np.asarray(x, dtype=np.float64)
    if x.ndim > 1:
        x = x.mean(axis=1)
    if highpass_hz:
        sos = signal.butter(4, highpass_hz / (0.5 * fs), btype="highpass", output="sos")
        x = signal.sosfilt(sos, x)
    onsets, offsets, mask, times = segment(x, fs)
    nfft = 2048 if fs > 30000 else 1024
    f, t, spec = signal.stft(x, fs, nperseg=nfft, noverlap=nfft * 3 // 4)
    power = np.abs(spec) ** 2
    if max_freq:
        keep = f <= max_freq
        f, power = f[keep], power[keep]
    active = np.interp(t, times, mask.astype(float)) > 0.5 if len(times) else np.zeros(0, bool)
    out = {
        "duration_s": len(x) / fs,
        "elements": len(onsets),
    }
    if len(onsets):
        durs = offsets - onsets
        out["element_s_median"] = float(np.median(durs))
        out["element_s_p10"] = float(np.percentile(durs, 10))
        out["element_s_p90"] = float(np.percentile(durs, 90))
        out["duty_cycle"] = float(np.sum(durs) / max(offsets[-1] - onsets[0], 1e-9))
    if len(onsets) > 1:
        ioi = np.diff(onsets)
        out["ioi_s_median"] = float(np.median(ioi))
        out["ioi_s_p10"] = float(np.percentile(ioi, 10))
    if active.any():
        p = power[:, active]
        peak = f[np.argmax(p, axis=0)]
        total = p.sum(axis=0) + 1e-30
        centroid = (f[:, None] * p).sum(axis=0) / total
        cum = np.cumsum(p, axis=0) / total
        lo = f[np.argmax(cum >= 0.05, axis=0)]
        hi = f[np.argmax(cum >= 0.95, axis=0)]
        flat = np.exp(np.mean(np.log(p + 1e-30), axis=0)) / (np.mean(p, axis=0) + 1e-30)
        out.update(
            {
                "peak_hz_median": float(np.median(peak)),
                "peak_hz_p10": float(np.percentile(peak, 10)),
                "peak_hz_p90": float(np.percentile(peak, 90)),
                "centroid_hz_median": float(np.median(centroid)),
                "band_lo_hz": float(np.median(lo)),
                "band_hi_hz": float(np.median(hi)),
                "flatness_median": float(np.median(flat)),
            }
        )
    return out


def pitch_track(x, fs, fmin, fmax, frame_s=0.02, hop_s=0.005, gate_db=40.0):
    """Autocorrelation pitch track. Returns ``(times, f0)``, NaN if unvoiced.

    The windowed autocorrelation is divided by the autocorrelation of the
    window (Boersma 1993, "Accurate short-term analysis of the fundamental
    frequency and the harmonics-to-noise ratio of a sampled sound", IFA
    Proceedings 17), which removes the bias towards short lags. Frames more
    than ``gate_db`` below the loudest frame are treated as unvoiced.
    """
    n = int(frame_s * fs)
    hop = int(hop_s * fs)
    fr = _frames(np.asarray(x, dtype=np.float64), n, hop)
    lag_min = max(int(fs / fmax), 2)
    lag_max = min(int(fs / fmin), n // 2)
    f0 = np.full(len(fr), np.nan)
    win = np.hanning(n)
    ac_win = np.correlate(win, win, "full")[n - 1 :]
    ac_win /= ac_win[0]
    energy = np.sum(fr**2, axis=1)
    gate = energy.max() * 10.0 ** (-gate_db / 10.0)
    for i, frame in enumerate(fr):
        if energy[i] < gate:
            continue
        frame = (frame - frame.mean()) * win
        ac = np.correlate(frame, frame, "full")[n - 1 :]
        if ac[0] <= 0:
            continue
        ac = ac[: lag_max + 2] / ac[0] / ac_win[: lag_max + 2]
        seg = ac[lag_min : lag_max + 1]
        k = int(np.argmax(seg))
        if seg[k] < 0.5 or k == 0 or k == len(seg) - 1:
            continue
        lag = k + lag_min
        if 1 <= k < len(seg) - 1:
            a, b, c = seg[k - 1], seg[k], seg[k + 1]
            denom = a - 2 * b + c
            if denom != 0:
                lag += 0.5 * (a - c) / denom
        f0[i] = fs / lag
    times = (np.arange(len(fr)) * hop + n / 2) / fs
    return times, f0
