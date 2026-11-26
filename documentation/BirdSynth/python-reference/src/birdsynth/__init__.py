"""birdsynth: offline synthesis of bird vocalizations and beak sounds.

Typical use::

    import birdsynth
    result = birdsynth.render(score_dict)          # numpy audio + metadata
    birdsynth.render_file("song.json", "song.wav")  # JSON score to WAV
"""

from .compose import Result, render, render_file
from .presets import load_preset, preset_names
from .schema import ScoreError, load, validate

__all__ = [
    "Result",
    "ScoreError",
    "load",
    "load_preset",
    "preset_names",
    "render",
    "render_file",
    "validate",
]
__version__ = "0.1.0"
