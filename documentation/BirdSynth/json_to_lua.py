#!/usr/bin/env python3
"""Convert the birdsynth JSON presets into Lua scripts for the birdsynth example.

Each preset becomes base-scripts/<preset>.lua: DefineBird from the score's bird (plus its
units), one DefineSyllable/DefineNoise/DefineBeak per distinct element after resolving the
library references (same merge as schema.resolve_refs), and the sequence as birdtalk items
played on OnStart. Format, seed and environment are not part of a script; the environment
is noted in the header (plugin controls, BirdRenderCli flags).

Usage: json_to_lua.py [--presets DIR] [--out DIR] [name ...]
"""

import argparse
import copy
import json
import textwrap
from pathlib import Path

HERE = Path(__file__).resolve().parent
PRESETS = HERE / "python-reference/src/birdsynth/presets"
OUT = HERE.parent.parent / "examples/birdsynth/base-scripts"

TIMELINE_KEYS = {"type", "at", "gap", "label", "ref"}
LEAF_FUNCTIONS = {
    "syllable": ("DefineSyllable", "Syllable"),
    "noise": ("DefineNoise", "NoiseItem"),
    "beak": ("DefineBeak", "BeakItem"),
}
REPEAT_KEYS = (
    "count",
    "interval",
    "spacing",
    "jitter",
    "accelerando",
    "pitch_step_semitones",
    "effort_step",
    "vary",
)
PLACEMENT_KEYS = ("at", "gap", "time_unit", "gain_db")
MAX_WIDTH = 100


def resolve(item, library, depth=0):
    """Merge a ref item with its library entry (item keys win); returns (item, library name)."""
    if "ref" not in item:
        return item, None
    if depth > 8:
        raise ValueError(f"reference chain too deep at '{item['ref']}'")
    name = item["ref"]
    base, _ = resolve(copy.deepcopy(library[name]), library, depth + 1)
    merged = {**base, **{k: v for k, v in item.items() if k != "ref"}}
    return merged, name


def lua_number(v):
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, int):
        return str(v)
    return repr(float(v))


def lua_inline(v):
    if isinstance(v, dict):
        return "{ " + ", ".join(f"{k} = {lua_inline(x)}" for k, x in v.items()) + " }"
    if isinstance(v, list):
        return "{ " + ", ".join(lua_inline(x) for x in v) + " }"
    if isinstance(v, str):
        return json.dumps(v)
    return lua_number(v)


def lua_value(v, indent=0):
    """Lua table constructor, broken over lines where one line would exceed MAX_WIDTH."""
    inline = lua_inline(v)
    if len(inline) + indent <= MAX_WIDTH or not isinstance(v, (dict, list)):
        return inline
    pad = " " * (indent + 4)
    if isinstance(v, dict):
        entries = [f"{pad}{k} = {lua_value(x, indent + 4)}," for k, x in v.items()]
    else:
        entries = [f"{pad}{lua_value(x, indent + 4)}," for x in v]
    return "{\n" + "\n".join(entries) + "\n" + " " * indent + "}"


class Converter:
    def __init__(self, score):
        self.score = score
        self.library = score.get("library", {})
        self.definitions = []
        self.by_spec = {}
        self.used_names = set()
        self.counters = {}

    def element_name(self, kind, spec, hint):
        key = (kind, json.dumps(spec, sort_keys=True))
        if key in self.by_spec:
            return self.by_spec[key]
        name = hint
        if name is None or name in self.used_names:
            stem = hint or kind
            n = self.counters.get(stem, 0)
            while name is None or name in self.used_names:
                n += 1
                name = f"{stem}{n}" if hint is None else f"{stem}_{n}"
            self.counters[stem] = n
        self.used_names.add(name)
        self.by_spec[key] = name
        define = LEAF_FUNCTIONS[kind][0]
        self.definitions.append(f"{define}({json.dumps(name)}, {lua_value(spec)})")
        return name

    def placement(self, item):
        return {k: item[k] for k in PLACEMENT_KEYS if k in item}

    def leaf(self, kind, item, hint, indent):
        spec = {k: v for k, v in item.items() if k not in TIMELINE_KEYS}
        name = self.element_name(kind, spec, hint)
        opts = {k: item[k] for k in ("at", "gap", "time_unit") if k in item}
        function = LEAF_FUNCTIONS[kind][1]
        return f"{function}({json.dumps(name)}" + (f", {lua_value(opts, indent)})" if opts else ")")

    def body(self, items, hint, indent):
        pad = " " * (indent + 4)
        lines = []
        for i, child in enumerate(items):
            child_hint = f"{hint}_{i + 1}" if hint and len(items) > 1 else hint
            lines.append(f"{pad}{self.item(child, child_hint, indent + 4)},")
        return "\n".join(lines)

    def container(self, function, keys, item, hint, indent):
        pad = " " * (indent + 4)
        entries = [f"{k} = {lua_value(item[k], indent + 4)}" for k in keys if k in item]
        head = ", ".join(entries)
        if len(head) + len(pad) + 1 > MAX_WIDTH:
            head = f",\n{pad}".join(entries)
        first = f"\n{pad}{head}," if head else ""
        return f"{function}{{{first}\n{self.body(item['body'], hint, indent)}\n{' ' * indent}}}"

    def item(self, raw, hint=None, indent=0):
        item, ref = resolve(raw, self.library)
        hint = ref or hint
        kind = item["type"]
        if kind in LEAF_FUNCTIONS:
            return self.leaf(kind, item, hint, indent)
        if kind == "silence":
            opts = {k: item[k] for k in ("at", "gap", "time_unit") if k in item}
            tail = f", {lua_value(opts, indent)}" if opts else ""
            return f"Silence({lua_number(item['duration'])}{tail})"
        if kind == "group":
            return self.container("Group", PLACEMENT_KEYS, item, hint, indent)
        if kind == "repeat":
            return self.container("Repeat", REPEAT_KEYS + PLACEMENT_KEYS, item, hint, indent)
        raise ValueError(f"unknown element type '{kind}'")

    def script(self, preset_name):
        sequence = {"type": "group", "body": self.score["sequence"]}
        song = self.container("Sequence", (), sequence, None, 0)
        bird = dict(self.score.get("bird", {}))
        if self.score.get("units"):
            bird["units"] = self.score["units"]
        lines = [
            "-- Generated by documentation/BirdSynth/json_to_lua.py from the Python reference",
            f"-- preset {preset_name}.json; edit the JSON and regenerate, not this file.",
        ]
        if "description" in self.score:
            wrapped = textwrap.wrap(self.score["description"], MAX_WIDTH - 3)
            lines += [f"-- {line}" for line in wrapped]
        environment = self.score.get("environment")
        if environment:
            text = ", ".join(f"{k} = {v}" for k, v in environment.items())
            lines.append(f"-- Score environment (plugin controls): {text}")
        lines += ["import \"birdtalk\"", "", f"DefineBird{lua_value(bird)}", ""]
        lines += [*self.definitions, ""]
        lines += [f"local song = {song}", ""]
        lines += ["function OnStart()", "    Play(song)", "end", ""]
        lines += ["function OnStop()", "    StopPatterns()", "end", ""]
        return "\n".join(lines)


def convert(path):
    return Converter(json.loads(path.read_text())).script(path.stem)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--presets", type=Path, default=PRESETS)
    parser.add_argument("--out", type=Path, default=OUT)
    parser.add_argument("names", nargs="*", help="preset names (default: all)")
    args = parser.parse_args()
    paths = [args.presets / f"{n}.json" for n in args.names] or sorted(args.presets.glob("*.json"))
    args.out.mkdir(parents=True, exist_ok=True)
    for path in paths:
        target = args.out / f"{path.stem}.lua"
        target.write_text(convert(path))
        print(f"{path.name} -> {target}")


if __name__ == "__main__":
    main()
