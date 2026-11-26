import json

import pytest

from birdsynth import schema

MIN = {"sequence": [{"type": "syllable", "duration": 0.1}]}


def test_minimal_score_gets_defaults():
    s = schema.validate(MIN)
    assert s["format"] == {} and s["units"] == {} and s["bird"] == {}


@pytest.mark.parametrize(
    "score,path",
    [
        ({"sequence": [{"type": "syllable", "duration": 0.1, "pitchh": 1}]}, "sequence[0]"),
        ({"sequence": [{"type": "syllable"}]}, "sequence[0].duration"),
        (
            {"sequence": [{"type": "syllable", "duration": 0.1, "pitch": {"from": 1, "to": -1}}]},
            "sequence[0].pitch",
        ),
        (
            {
                "sequence": [
                    {
                        "type": "repeat",
                        "count": 2,
                        "interval": 0.1,
                        "spacing": 0.1,
                        "body": [{"type": "silence", "duration": 0.1}],
                    }
                ]
            },
            "sequence[0]",
        ),
        (
            {"sequence": [{"type": "repeat", "count": 2, "body": [{"type": "nope"}]}]},
            "sequence[0].body[0].type",
        ),
        ({"bird": {"tract": {"oec": {"q": 0}}}, **MIN}, "bird.tract.oec.q"),
        ({"format": {"bit_depth": 12}, **MIN}, "format.bit_depth"),
        ({"bird": {"syrinx": {"source": "flow"}}, **MIN}, "bird.syrinx.source"),
        (
            {"bird": {"syrinx": {"roughness_bandwidth": 0}}, **MIN},
            "bird.syrinx.roughness_bandwidth",
        ),
        ({"bird": {"tract": {"eq": [[2, 0], [1, -3]]}}, **MIN}, "bird.tract.eq[1]"),
        ({"bird": {"tract": {"eq": [[2, 0, 1]]}}, **MIN}, "bird.tract.eq[0]"),
        ({"bird": {"tract": {"eq": [[2, -99]]}}, **MIN}, "bird.tract.eq[0]"),
        ({"bird": {"tract": {"eq": {"points": []}}}, **MIN}, "bird.tract.eq.points"),
        ({"bird": {"tract": {"formants": [{"q": 3}]}}, **MIN}, "bird.tract.formants[0].freq"),
        (
            {"bird": {"tract": {"formants": [{"freq": 1, "bw": 3}]}}, **MIN},
            "bird.tract.formants[0]",
        ),
        ({"sequence": [{"ref": "missing"}]}, "sequence[0].ref"),
    ],
)
def test_errors_name_the_path(score, path):
    with pytest.raises(schema.ScoreError) as exc:
        schema.validate(score)
    assert str(exc.value).startswith(path + ":")


def test_library_refs_merge_and_nest():
    score = {
        "library": {
            "a": {"type": "syllable", "duration": 0.1, "pitch": 2.0},
            "b": {"ref": "a", "duration": 0.3},
        },
        "sequence": [{"ref": "b", "pitch": 1.5}],
    }
    s = schema.validate(score)
    assert s["sequence"][0] == {"type": "syllable", "duration": 0.3, "pitch": 1.5}


def test_load_reports_json_position(tmp_path):
    p = tmp_path / "bad.json"
    p.write_text('{"sequence": [}')
    with pytest.raises(schema.ScoreError, match="line 1"):
        schema.load(p)
    p.write_text(json.dumps(MIN))
    assert schema.load(p)["sequence"][0]["type"] == "syllable"
