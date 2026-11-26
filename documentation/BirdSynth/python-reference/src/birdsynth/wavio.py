"""WAV file writing and reading (PCM 16/24 bit via ``wave``, float 32 via scipy)."""

import wave
from pathlib import Path

import numpy as np
from scipy.io import wavfile


def write(path, data, fs, bit_depth=24):
    """Write ``data`` (shape (n,) or (n, channels), range -1..1) to ``path``."""
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    data = np.asarray(data, dtype=np.float64)
    if data.ndim == 1:
        data = data[:, None]
    data = np.clip(data, -1.0, 1.0)
    if bit_depth == 32:
        wavfile.write(path, int(fs), data.astype(np.float32))
        return path
    if bit_depth == 16:
        raw = np.round(data * 32767.0).astype("<i2").tobytes()
        width = 2
    elif bit_depth == 24:
        ints = np.round(data * 8388607.0).astype("<i4")
        raw = ints.view(np.uint8).reshape(-1, 4)[:, :3].tobytes()
        width = 3
    else:
        raise ValueError(f"unsupported bit depth {bit_depth}")
    with wave.open(str(path), "wb") as w:
        w.setnchannels(data.shape[1])
        w.setsampwidth(width)
        w.setframerate(int(fs))
        w.writeframes(raw)
    return path


def read(path):
    """Read a WAV file as float64 in -1..1. Returns ``(data, fs)``."""
    fs, data = wavfile.read(path)
    if data.dtype == np.int16:
        data = data / 32768.0
    elif data.dtype == np.int32:
        data = data / 2147483648.0
    elif data.dtype == np.uint8:
        data = (data.astype(np.float64) - 128.0) / 128.0
    return data.astype(np.float64), fs
