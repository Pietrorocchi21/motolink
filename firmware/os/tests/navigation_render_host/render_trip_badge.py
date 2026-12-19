"""Render badge states emitted from the private console bench, offline."""

import copy
import json
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

from render import contrast, load_art, render, tag

STYLES = {
    "waiting": ("Attesa GPS", "#d4c8dd"),
    "recording": ("Registrazione", "#edc2ff"),
    "gps_gap": ("Traccia in pausa", "#ffd68a"),
    "saving": ("Salvataggio…", "#d4c8dd"),
    "saved": ("Traccia salvata", "#afedca"),
    "incomplete": ("Traccia incompleta", "#ffd68a"),
    "empty": ("Nessun punto salvato", "#d4c8dd"),
    "failed": ("Traccia non salvata", "#ffb9b9"),
}


def overlay(svg, key):
    if key == "idle":
        return
    label, color = STYLES[key]
    assert contrast(color, "#161022") >= 4.5
    face = svg.find(f"./{tag('g')}")
    badge = ET.SubElement(face, tag("g"), {"class": "trip-badge", "aria-label": label})
    ET.SubElement(badge, tag("rect"), x="107", y="287", width="186", height="34",
                  rx="17", fill="#161022", stroke="#514060")
    ET.SubElement(badge, tag("text"), {
        "x": "200", "y": "309", "text-anchor": "middle", "font-family": "sans-serif",
        "font-size": "15", "font-weight": "600", "fill": color,
    }).text = label


def main():
    html, output = map(Path, sys.argv[1:])
    output.mkdir(parents=True, exist_ok=True)
    art, arrow = load_art(html)
    replies = [json.loads(line) for line in sys.stdin if line.strip()]
    states = [r["trip_badge"] for r in replies if "trip_badge" in r]
    assert states == ["waiting", "gps_gap", "recording", "recording", "saving", "saved", "empty"]
    for key in dict.fromkeys(states):
        nav = {"valid": key != "gps_gap", "status": "gps", "opacity": 10000,
               "arc": 4000, "meters": 180, "turn": "left"}
        base = render(nav, art, arrow)
        frame = copy.deepcopy(base)
        overlay(frame, key)
        ET.ElementTree(frame).write(output / f"trip-{key}.svg", encoding="utf-8", xml_declaration=True)
        face = frame.find(f"./{tag('g')}")
        group = face.find(f"./{tag('g')}[@class='trip-badge']")
        assert group.find(tag("text")).text == STYLES[key][0]
        face.remove(group)
        assert ET.tostring(frame) == ET.tostring(base)  # No changes to arrow / distance / ring.


if __name__ == "__main__":
    main()
