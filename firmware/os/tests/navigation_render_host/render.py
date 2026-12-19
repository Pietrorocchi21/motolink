"""Render fixed C++ frames using the existing preview SVG art, no network."""

import copy
import json
import math
import os
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET

NS = "http://www.w3.org/2000/svg"
ET.register_namespace("", NS)
ART_LENGTH = 181 * (2 * math.pi - 2 * math.asin(272 / (2 * 181)))


def tag(name):
    return f"{{{NS}}}{name}"


def part(html, css_class):
    source = re.search(rf'<svg class="{css_class}"[^>]*>.*?</svg>', html, re.S)
    if source is None:
        raise ValueError(f"{css_class} SVG missing")
    return ET.fromstring(source[0].replace("<svg ", f'<svg xmlns="{NS}" ', 1))


def load_art(html):
    # Exercise the same SVG assertions without distributing the private artwork.
    if os.environ.get("OMNIRIQ_BENCH_ART") == "synthetic":
        art = ET.Element(tag("svg"), {"class": "art"})
        ET.SubElement(art, tag("path"), {"class": "bar", "d": "M10 10H90"})
        arrow = ET.Element(tag("svg"), {"class": "cue-arrow"})
        ET.SubElement(arrow, tag("path"), d="M90 40H20L40 20")
        return art, arrow
    markup = html.read_text(encoding="utf-8")
    return part(markup, "art"), part(markup, "cue-arrow")


def contrast(a, b):
    def luminance(rgb):
        srgb = [int(rgb[i:i+2], 16) / 255 for i in (1, 3, 5)]
        linear = [x / 12.92 if x <= .04045 else ((x + .055) / 1.055) ** 2.4 for x in srgb]
        return sum(x * w for x, w in zip(linear, (.2126, .7152, .0722)))
    lo, hi = sorted((luminance(a), luminance(b)))
    return (hi + .05) / (lo + .05)


def route_map(vertices, opacity):
    """Fit local east/north coordinates uniformly below the maneuver cue.

    The caller supplies only vertices for the current confirmed observation.
    This is an offline trace, not a basemap or a live GPS/heading marker.
    """
    if not vertices or not 2 <= len(vertices) <= 512:
        return None
    if not all(math.isfinite(v) and abs(v) <= 100_000 for p in vertices for v in p):
        return None
    x, y = zip(*vertices)
    dx, dy = max(x) - min(x), max(y) - min(y)
    if max(dx, dy) < 1:
        return None
    scale = min(112 / dx if dx else math.inf, 54 / dy if dy else math.inf)
    cx, cy = (max(x) + min(x)) / 2, (max(y) + min(y)) / 2
    points = [(200 + (a - cx) * scale, 302 - (b - cy) * scale) for a, b in vertices]
    group = ET.Element(tag("g"), {"class": "map", "opacity": f"{opacity:.4f}"})
    ET.SubElement(group, tag("polyline"), {
        "class": "route-trace", "points": " ".join(f"{a:.2f},{b:.2f}" for a, b in points),
        "stroke": "#9f70dc", "stroke-width": "4", "stroke-linecap": "round",
        "stroke-linejoin": "round", "fill": "none",
    })
    # Mark the supplied match, not a simulated moving dot based on distance.
    ET.SubElement(group, tag("circle"), {"class": "route-match",
        "cx": f"{points[0][0]:.2f}", "cy": f"{points[0][1]:.2f}",
        "r": "4.5", "fill": "#d9b8ff", "stroke": "#08070e", "stroke-width": "1.5",
    })
    return group


def render(state, art, arrow, *, vertices=None):
    svg = ET.Element(tag("svg"), viewBox="0 0 400 430", width="400", height="430")
    ET.SubElement(svg, tag("title")).text = "Omniriq One · simulazione su PC"
    clip = ET.SubElement(ET.SubElement(svg, tag("defs")), tag("clipPath"), id="panel")
    ET.SubElement(clip, tag("circle"), cx="200", cy="200", r="199")
    face = ET.SubElement(svg, tag("g"), {"clip-path": "url(#panel)"})
    ET.SubElement(face, tag("rect"), width="400", height="400", fill="#08070e")
    valid, opacity = state["valid"], state["opacity"] / 10000
    if valid and state["status"] == "guidance" and opacity:
        projection = route_map(vertices, opacity)
        if projection is not None:
            face.append(projection)
    for element in art.findall(f"./{tag('path')}"):
        if not valid:
            break
        arc = copy.deepcopy(element)
        arc.attrib.pop("pathLength", None)
        if element.get("class") == "bar":
            if not state["arc"]:
                continue
            arc.set("stroke-dasharray", f"{ART_LENGTH * state['arc'] / 10000:.6f} {ART_LENGTH:.6f}")
        face.append(arc)
    if valid:
        icon = copy.deepcopy(arrow)
        icon.attrib.update(x="148", y="107", width="104", height="81")
        direction = state["turn"]
        stroke = icon.find(tag("path"))
        if direction == "right":
            stroke.set("transform", "translate(110 0) scale(-1 1)")
        elif direction == "straight":
            stroke.set("d", "M55 73V15m-22 22L55 15l22 22")
        elif direction != "left":
            raise ValueError(f"Unknown guided direction: {direction}")
        face.append(icon)
        label = "Ora" if not state["meters"] else f'{state["meters"]} m'
        ET.SubElement(face, tag("text"), {
            "class": "distance", "x": "200", "y": "253", "fill": "#f5f2fb",
            "text-anchor": "middle", "font-family": "sans-serif", "font-weight": "700",
            "font-size": "63",
        }).text = label
    else:
        copy_by_status = {
            "idle": ("Nessun percorso", ""),
            "gps": ("GPS assente", "Indicazioni in pausa"),
            "matching": ("Verifica percorso", "Indicazioni in pausa"),
            "unavailable": ("Indicazioni non disponibili", ""),
        }
        heading, subheading = copy_by_status[state["status"]]
        for cls, y, size, color, weight, text in (
            ("nav-status", "194", "30", "#f5f2fb", "700", heading),
            ("nav-status-detail", "230", "21", "#cabfd7", "400", subheading),
        ):
            if text:
                ET.SubElement(face, tag("text"), {
                    "class": cls, "x": "200", "y": y, "fill": color, "text-anchor": "middle",
                    "font-family": "sans-serif", "font-weight": weight, "font-size": size,
                }).text = text
    ET.SubElement(svg, tag("text"), {
        "x": "200", "y": "420", "fill": "#8757ae", "font-family": "sans-serif",
        "font-size": "11", "text-anchor": "middle",
    }).text = "PROTOTIPO SU PC · DATI SIMULATI"
    # The trace sits below the arrow and distance, so it needs no overlay.
    assert contrast("#9f70dc", "#08070e") >= 4.5
    assert contrast("#dbadff", "#08070e") >= 4.5
    return svg


def main():
    html, output = map(Path, sys.argv[1:])
    art, arrow = load_art(html)
    actual = [json.loads(line) for line in sys.stdin if line.strip()]
    assert [(s["label"], s["layout"], s["valid"], s["meters"], s["arc"], s["opacity"]) for s in actual] == [
        ("idle", "arrow", False, 0, 0, 0),
        ("initial", "arrow", True, 300, 0, 0), ("start", "arrow", True, 180, 0, 0),
        ("mid-arrow", "arrow", True, 180, 3000, 0), ("mid-map", "map", True, 180, 3000, 0),
        ("settled", "map", True, 180, 4000, 7100), ("fully-map", "map", True, 180, 4000, 10000),
        ("no-fix", "map", False, 0, 0, 0), ("waiting-for-match", "map", False, 0, 0, 0),
        ("at-turn", "map", True, 0, 10000, 0), ("stopped", "map", False, 0, 0, 0),
        ("left", "arrow", True, 100, 0, 0), ("right", "arrow", True, 100, 0, 0),
        ("straight", "arrow", True, 100, 0, 0),
    ]
    # Synthetic confirmed sample to next turn: 12 + 110 + 58 = 180 m.
    # Other valid frames can deliberately carry no geometry; never invent it.
    route = ((0, 0), (12, 0), (12, 110), (-46, 110))
    sample_labels = {"mid-arrow", "mid-map", "settled", "fully-map"}
    frames = {state["label"]: render(
        state, art, arrow, vertices=route if state["label"] in sample_labels else None)
        for state in actual}
    selectors = [f".//{tag(t)}[@class='{cls}']" for t, cls in (
        ("svg", "cue-arrow"), ("text", "distance"), ("path", "bar")
    )]
    for selector in selectors:
        before = frames["mid-arrow"].find(selector)
        after = frames["mid-map"].find(selector)
        assert before is not None and after is not None and ET.tostring(before) == ET.tostring(after)
        assert frames["no-fix"].find(selector) is None
        assert frames["waiting-for-match"].find(selector) is None
    assert frames["mid-arrow"].find(f".//{tag('g')}[@class='map']") is None
    map_selector = f".//{tag('g')}[@class='map']"
    assert frames["mid-map"].find(map_selector) is None
    assert frames["settled"].find(map_selector).get("opacity") == "0.7100"
    assert frames["fully-map"].find(map_selector).get("opacity") == "1.0000"
    assert frames["no-fix"].find(map_selector) is None
    assert frames["waiting-for-match"].find(map_selector) is None
    settled = next(s for s in actual if s["label"] == "settled")
    for bad_route in (None, [(0, 0)], [(4, 9), (4, 9)], [(0, 0), (math.nan, 40)]):
        assert render(settled, art, arrow, vertices=bad_route).find(map_selector) is None
    for status in ("gps", "matching", "idle"):
        # Stale opacity/geometry still cannot leak onto an invalid frame.
        refused = dict(settled, status=status, valid=False)
        assert render(refused, art, arrow, vertices=route).find(map_selector) is None
    fade_out = render(dict(settled, layout="arrow", opacity=3700), art, arrow, vertices=route)
    assert fade_out.find(map_selector).get("opacity") == "0.3700"
    assert render(dict(settled, layout="arrow", opacity=0), art, arrow, vertices=route).find(map_selector) is None
    full = frames["fully-map"].find(map_selector)
    trace = full.find(tag("polyline"))
    coords = [tuple(map(float, xy.split(","))) for xy in trace.get("points").split()]
    assert len(coords) == 4 and coords[0][1] == coords[1][1] and coords[1][0] == coords[2][0]
    assert coords[3][0] < coords[2][0] and coords[3][1] == coords[2][1]
    assert all(144 <= x <= 256 and 275 <= y <= 329 for x, y in coords)
    for selector in selectors[:2]:
        baseline = frames["mid-arrow"].find(selector)
        assert ET.tostring(baseline) == ET.tostring(frames["fully-map"].find(selector))
    status_selector = f".//{tag('text')}[@class='nav-status']"
    assert frames["no-fix"].find(status_selector).text == "GPS assente"
    assert frames["waiting-for-match"].find(status_selector).text == "Verifica percorso"
    assert frames["at-turn"].find(status_selector) is None
    for idle in ("idle", "stopped"):
        assert frames[idle].find(status_selector).text == "Nessun percorso"
        assert frames[idle].find(map_selector) is None
        assert all(frames[idle].find(selector) is None for selector in selectors)
    assert contrast("#cabfd7", "#08070e") >= 4.5
    selector = f".//{tag('svg')}[@class='cue-arrow']"
    left, right, straight = (frames[key].find(selector) for key in ("left", "right", "straight"))
    for icon in (left, right, straight):
        assert tuple(icon.get(key) for key in ("x", "y", "width", "height")) == ("148", "107", "104", "81")
    assert left.find(tag("path")).get("transform") is None
    assert right.find(tag("path")).get("transform") == "translate(110 0) scale(-1 1)"
    assert straight.find(tag("path")).get("d") != left.find(tag("path")).get("d")
    for name, frame in frames.items():
        ET.ElementTree(frame).write(output / f"{name}.svg", encoding="utf-8", xml_declaration=True)


if __name__ == "__main__":
    main()
