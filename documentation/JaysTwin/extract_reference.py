#!/usr/bin/env python3
"""Traces the amplitude envelope of the two panels of the GuitMod Twin Reverb tremolo figure.

Standard library only. Arguments: the original figure (its ruler gives the time scale), the silhouette of the same
size (black waveform on white), the output directory. Writes PyConPlot series (time against gain, linear and in dB),
peak normalised and shifted so that the first falling edge through 50 % is at t = 0.
"""
import math
import struct
import sys
import zlib
from pathlib import Path

PANELS = {"slow": (29, 372), "fast": (380, 723)}
RULER_ROW = 20
MINOR_TICK_SECONDS = 0.05
DARK_LEVEL = 128
EDGE_ROWS = 2
FLOOR_DB_LIMIT = 0.003
SECONDS_BEFORE_EDGE = 0.15
CHANNELS_BY_COLOUR_TYPE = {2: 3, 6: 4}


class Image:
    def __init__(self, path):
        data = path.read_bytes()
        position = 8
        compressed = b""
        while position < len(data):
            length, kind = struct.unpack(">I4s", data[position:position + 8])
            body = data[position + 8:position + 8 + length]
            if kind == b"IHDR":
                self.width, self.height, depth, colour_type, _, _, interlace = struct.unpack(">IIBBBBB", body)
            elif kind == b"IDAT":
                compressed += body
            position += 12 + length
        assert depth == 8 and interlace == 0 and colour_type in CHANNELS_BY_COLOUR_TYPE, "unsupported PNG"
        self.channels = CHANNELS_BY_COLOUR_TYPE[colour_type]
        self.rows = self.unfilter(zlib.decompress(compressed))

    def unfilter(self, raw):
        stride = self.width * self.channels
        rows = []
        previous = bytearray(stride)
        for y in range(self.height):
            filter_type = raw[y * (stride + 1)]
            line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
            for i in range(stride):
                left = line[i - self.channels] if i >= self.channels else 0
                up = previous[i]
                up_left = previous[i - self.channels] if i >= self.channels else 0
                predictor = (0, left, up, (left + up) >> 1, paeth(left, up, up_left))[filter_type]
                line[i] = (line[i] + predictor) & 255
            rows.append(line)
            previous = line
        return rows

    def red(self, x, y):
        return self.rows[y][self.channels * x]

    def brightness(self, x, y):
        offset = self.channels * x
        return sum(self.rows[y][offset:offset + 3])


def paeth(a, b, c):
    pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def pixels_per_second(original):
    dark = [x for x in range(original.width) if original.brightness(x, RULER_ROW) < 150]
    spacings = [b - a for a, b in zip(dark, dark[1:]) if 60 < b - a < 75]
    return sum(spacings) / len(spacings) / MINOR_TICK_SECONDS


def column_half_height(silhouette, x, first_row, last_row):
    ys = [y for y in range(first_row, last_row) if silhouette.red(x, y) < DARK_LEVEL]
    touches_edge = ys and (ys[0] <= first_row + EDGE_ROWS or ys[-1] >= last_row - EDGE_ROWS)
    return None if not ys or touches_edge else (ys[-1] - ys[0]) / 2.0


def envelope(silhouette, first_row, last_row):
    values = [column_half_height(silhouette, x, first_row, last_row) for x in range(silhouette.width)]
    valid = [v for v in values if v is not None]
    for x, value in enumerate(values):
        if value is None:
            values[x] = values[x - 1] if x > 0 and values[x - 1] is not None else valid[0]
    peak = max(valid)
    return [v / peak for v in values]


def first_falling_edge(gain, per_second):
    lookback = int(0.02 * per_second)
    for x in range(lookback, len(gain)):
        if gain[x - 1] >= 0.5 > gain[x] and max(gain[x - lookback:x]) > 0.8:
            return x - 1 + (gain[x - 1] - 0.5) / (gain[x - 1] - gain[x])
    raise ValueError("no falling edge found")


def write_series(path, label, points, to_db):
    with open(path, "w") as out:
        out.write(f"#{label}\n")
        for t, g in points:
            out.write(f"{t:.5f} {20.0 * math.log10(max(g, FLOOR_DB_LIMIT)) if to_db else g:.5f}\n")


def main():
    original = Image(Path(sys.argv[1]))
    silhouette = Image(Path(sys.argv[2]))
    out_dir = Path(sys.argv[3])
    assert (original.width, original.height) == (silhouette.width, silhouette.height), "sizes differ"
    per_second = pixels_per_second(original)
    for name, (first_row, last_row) in PANELS.items():
        gain = envelope(silhouette, first_row, last_row)
        edge = first_falling_edge(gain, per_second)
        points = [((x - edge) / per_second, g) for x, g in enumerate(gain)
                  if (x - edge) / per_second >= -SECONDS_BEFORE_EDGE]
        write_series(out_dir / f"tm_ref_{name}_lin.txt", "reference (traced silhouette)", points, False)
        write_series(out_dir / f"tm_ref_{name}_db.txt", "reference (traced silhouette)", points, True)
        print(f"{name}: {per_second:.1f} px/s, first falling edge at {edge / per_second:.4f} s in the figure")


if __name__ == "__main__":
    main()
