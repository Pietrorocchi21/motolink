"""Render two simulation fixtures as round Omniriq One navigation previews."""
import argparse
import json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("fixtures", type=Path)
p.add_argument("output", type=Path)
a = p.parse_args()
active, missing = [json.loads(line) for line in a.fixtures.read_text().splitlines()]
assert active["direction"] == "left" and missing["direction"] is None
img = Image.new("RGB", (850, 1050), "#0e0c15")
d = ImageDraw.Draw(img)


def text(x, y, value, size, color, weight="Regular", anchor="mm"):
    stem = "DejaVuSans-Bold.ttf" if weight == "Bold" else "DejaVuSans.ttf"
    font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/" + stem, size)
    d.text((x, y), value, font=font, fill=color, anchor=anchor)


def dial(x, y, r):
    d.ellipse((x-r-9, y-r-9, x+r+9, y+r+9), fill="#17131f", outline="#383044", width=2)
    d.ellipse((x-r, y-r, x+r, y+r), fill="#050505", outline="#635375", width=2)


d.rectangle((61,49,81,56),fill="#B620F5")
text(96, 54, "OMNIRIQ ONE  /  NAVIGAZIONE", 19, "#d5b9ff", "Bold", "lm")
text(62, 103, "La prossima svolta", 43, "#fff", "Bold", "lm")
text(63, 144, "Prototipo del display • percorso simulato", 18, "#c2b9cf", anchor="lm")
cx, cy = 425, 463
dial(cx, cy, 255)
d.arc((185,223,665,703), 222, 318, fill="#B620F5", width=7)
text(cx, 291, "SVOLTA A SINISTRA", 24, "#e1c8ff", "Bold")
# One continuous, rounded turn cue angled to the left.
arrow = "#d79aff"
d.line([(487,468),(487,393),(345,393)], fill=arrow, width=23, joint="curve")
d.ellipse((476,457,498,479), fill=arrow)
d.polygon([(318,393),(382,349),(382,437)],fill=arrow)
text(cx-23, 555, str(active["meters"]), 104, "#FFFFFF", "Bold")
text(534, 581, "m", 48, "#FFFFFF", "Bold")
cx2, cy2 = 202, 882
dial(cx2, cy2, 116)
text(cx2, cy2-10, "Navigazione", 22, "#f7f0ff", "Bold")
text(cx2, cy2+22, "in attesa", 17, "#bdb1c9")
text(360, 864, "Senza una manovra valida", 27, "#f7f0ff", "Bold", "lm")
text(360, 904, "Nessuna freccia o distanza da indovinare.", 19, "#c2b9cf", anchor="lm")
img.save(a.output)
