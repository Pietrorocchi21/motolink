"""Render and check successive, already matched positions from the C++ fixture."""

import json
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

from render import load_art, render, tag


def main():
    html, output = map(Path, sys.argv[1:])
    art, arrow = load_art(html)
    states = {frame["label"]: frame for frame in map(json.loads, sys.stdin)}
    expected_guide = ("initial", "advanced", "old-sample", "old-sequence",
                      "recovered-on-vertex", "arrow-only", "late-old-route", "new-route", "at-turn")
    expected_map = ("initial", "advanced", "recovered-on-vertex", "new-route")
    assert len(states) == 13
    assert tuple(k for k, s in states.items() if s["valid"]) == expected_guide
    assert tuple(k for k, s in states.items() if s["vertices"]) == expected_map
    assert [states[k]["meters"] for k in expected_map] == [180, 148, 58, 180]
    assert [states[k]["arc"] for k in expected_map] == [0, 1700, 6700, 0]
    assert states["advanced"]["vertices"][0] == [12000, 20000]
    assert states["recovered-on-vertex"]["vertices"] == [[12000, 110000], [-46000, 110000]]
    output.mkdir(parents=True, exist_ok=True)
    maps = {}
    for key, state in states.items():
        vertices = [(e / 1000, n / 1000) for e, n in state["vertices"]]
        svg = render(state, art, arrow, vertices=vertices)
        maps[key] = svg.find(f".//{tag('polyline')}[@class='route-trace']")
        assert (maps[key] is not None) == (key in expected_map)
        assert (svg.find(f".//{tag('text')}[@class='distance']") is not None) == (key in expected_guide)
        ET.ElementTree(svg).write(output / (key + ".svg"), encoding="utf-8")
    assert len({maps[k].get("points") for k in expected_map}) == len(expected_map)
    (output / "replay.json").write_text(json.dumps(list(states.values()), indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
