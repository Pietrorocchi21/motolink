from pathlib import Path
import sys
html=Path(sys.argv[1]).read_text()
map_paths=html.split('<g class="map">',1)[1].split('</svg>',1)[0].split('<path d="M64',1)[0].rsplit('</g>',1)[0]
arc="M64 322 A181 181 0 1 1 336 322"
arrow='M95 72V37H24m21-21L24 37l21 21'
out=['''<svg xmlns="http://www.w3.org/2000/svg" width="1040" height="670" viewBox="0 0 1040 670">
<defs><radialGradient id="bg"><stop stop-color="#29243e"/><stop offset="1" stop-color="#0a0910"/></radialGradient><linearGradient id="bezel" x1="0" x2="1" y1="0" y2="1" gradientUnits="objectBoundingBox"><stop stop-color="#777381"/><stop offset=".37" stop-color="#302b3b"/><stop offset=".57" stop-color="#8f8396"/><stop offset=".84" stop-color="#32283a"/><stop offset="1" stop-color="#51465c"/></linearGradient><radialGradient id="scrim"><stop stop-color="#08070e" stop-opacity=".69"/><stop offset=".62" stop-color="#08070e" stop-opacity=".42"/><stop offset="1" stop-color="#08070e" stop-opacity="0"/></radialGradient><clipPath id="dial"><circle cx="200" cy="200" r="194"/></clipPath></defs>
<rect width="1040" height="670" fill="url(#bg)"/>
<g font-family="DejaVu Sans" text-anchor="middle" fill="#f3ecfd">
<text x="520" y="46" font-size="13" font-weight="700" fill="#d4a9ff" letter-spacing="3">OMNIRIQ ONE  /  PROTOTIPO</text>
<text x="520" y="106" font-size="53" font-weight="700" letter-spacing="-2">Navigazione</text>
<text x="520" y="144" font-size="17" fill="#c6bad7">Due viste, la stessa prossima svolta.</text>''']
for x, map_on in [(86,False),(554,True)]:
    out.append(f'<g transform="translate({x} 174)">')
    out.append('<circle cx="200" cy="202" r="199" fill="#000" opacity=".58"/><circle cx="200" cy="200" r="198" fill="#302a39"/><circle cx="200" cy="200" r="193" fill="#090710"/><g clip-path="url(#dial)">')
    if map_on: out.append(map_paths.replace('class="path-point"', ''))
    for color, dash in [('#34303d',''),('#cf93ff',' stroke-dasharray="332 999"')]:
        out.append(f'<path d="{arc}" fill="none" stroke="{color}" stroke-width="4" stroke-linecap="round"{dash}/>')
    if map_on:
        out.append('<ellipse cx="200" cy="210" rx="155" ry="138" fill="url(#scrim)"/>')
    out.append(f'<path d="{arrow}" transform="translate(145 118)" fill="none" stroke="#dbadff" stroke-width="13" stroke-linecap="round" stroke-linejoin="round"/><text x="200" y="276" font-size="80" font-weight="700" letter-spacing="-3">180<tspan font-size="28" fill="#d9cfe5" letter-spacing="0"> m</tspan></text>')
    out.append('</g></g>')
out.append('<text x="286" y="611" font-size="14" font-weight="700" letter-spacing="2">01  /  SOLO FRECCIA</text><text x="754" y="611" font-size="14" font-weight="700" letter-spacing="2">02  /  CON MINIMAPPA</text><text x="520" y="649" font-size="13" fill="#bbaacb">A 180 m su 300 m, l’arco è pieno al 40%. Percorso e strade simulati.</text></g></svg>')
Path(sys.argv[2]).write_text(''.join(out))
