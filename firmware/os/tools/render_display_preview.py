"""Render synthetic display-state fixtures as a presentation PNG (requires Pillow)."""
import argparse
import json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("fixtures", type=Path)
parser.add_argument("output", type=Path)
args = parser.parse_args()
views = [json.loads(line) for line in args.fixtures.read_text().splitlines()]
if len(views) != 4:
    parser.error("Expected four independent simulation fixtures")
image = Image.new("RGB", (880, 1050), "#0e0b15")
draw = ImageDraw.Draw(image)
fonts = Path("/usr/share/fonts/truetype/dejavu")


def label(x, y, value, size, color="#f4efff", *, bold=False, anchor="mm"):
    suffix = "-Bold" if bold else ""
    font = ImageFont.truetype(str(fonts / f"DejaVuSans{suffix}.ttf"), size)
    draw.text((x, y), value, fill=color, font=font, anchor=anchor)


label(56, 48, "OMNIRIQ ONE  /  FIRMWARE", 18, "#c8a9ff", bold=True, anchor="lm")
label(56, 91, "Il display circolare", 37, bold=True, anchor="lm")
label(56, 131, "Anteprima da dati simulati • nessun display collegato", 18, "#b9afca", anchor="lm")
for i, view in enumerate(views):
    x, y = (241 if i % 2 == 0 else 639), (351 if i < 2 else 798)
    disabled = view["screen"] == "fault"
    waiting = view["speed_kmh"] is None
    accent = "#fca5a5" if disabled else "#b983ff"
    draw.ellipse((x-169,y-169,x+169,y+169), fill="#17131f", outline="#48395d", width=5)
    draw.ellipse((x-155,y-155,x+155,y+155), fill="#09080d", outline="#282031", width=3)
    draw.arc((x-142,y-142,x+142,y+142), 217, 323, fill=accent, width=5)
    title, main, sub, footer = (
        ("OMNIRIQ OS", "Avvio", "Inizializzazione", "01  /  AVVIO")
        if view["screen"] == "boot" else
        ("DIAGNOSTICA", "Guasto", f"Codice {view['fault']}", "04  /  ERRORE")
        if disabled else
        ("VELOCITÀ GPS", "—", "Nessun fix", "02  /  GPS NON DISPONIBILE")
        if waiting else
        ("VELOCITÀ GPS", str(round(view["speed_kmh"])), "km/h", "03  /  FIX GPS VALIDO")
    )
    label(x,y-84,title,15,accent,bold=True)
    label(x,y-7,main,74 if view["screen"] == "dashboard" else 44,bold=True)
    label(x,y+54,sub,19,"#cdc2dc")
    link = {"off":"BT non attivo","waiting":"BT in attesa",
            "connected":"BT connesso","unavailable":"BT non disponibile"}[view["link"]]
    draw.rounded_rectangle((x-108,y+85,x+108,y+121),18,fill="#22192f")
    label(x,y+103,link,15,"#e0cef6")
    label(x,y+199,footer,17,"#d4c3ed",bold=True)
image.save(args.output)
