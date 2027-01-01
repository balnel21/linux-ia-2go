#!/usr/bin/env python3
# Genere les icones de boutons de barre de titre IceWM du theme Azatoth.
# Chaque XPM contient 2 images empilees verticalement : normale (haut) et pressee (bas).
# Etats : A = fenetre active, I = fenetre inactive, O = survol (rollover).
import os, sys
from PIL import Image, ImageDraw

S = 20
COLORS = {
    # etat: (fond bouton min/max/restore, fond bouton fermer, couleur du symbole)
    "A": ("#334155", "#dc2626", "#f8fafc"),
    "I": ("#1f2937", "#7f1d1d", "#94a3b8"),
    "O": ("#3b82f6", "#ef4444", "#ffffff"),
}

def dark(c):
    r, g, b = int(c[1:3], 16), int(c[3:5], 16), int(c[5:7], 16)
    return "#%02x%02x%02x" % (int(r*0.75), int(g*0.75), int(b*0.75))

def render(kind, state, pressed):
    bg, closebg, fg = COLORS[state]
    if pressed:
        bg, closebg = dark(bg), dark(closebg)
    im = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    fill = closebg if kind == "close" else bg
    d.rounded_rectangle((1, 1, S-2, S-2), radius=4, fill=fill)
    o = 1 if pressed else 0
    if kind == "close":
        d.line((6+o, 6+o, 13+o, 13+o), fill=fg, width=2)
        d.line((13+o, 6+o, 6+o, 13+o), fill=fg, width=2)
    elif kind == "maximize":
        d.rectangle((5+o, 5+o, 14+o, 14+o), outline=fg, width=1)
        d.rectangle((5+o, 5+o, 14+o, 7+o), fill=fg)
    elif kind == "minimize":
        d.rectangle((5+o, 13+o, 14+o, 14+o), fill=fg)
    elif kind == "restore":
        d.rectangle((8+o, 5+o, 15+o, 12+o), outline=fg, width=1)
        d.rectangle((4+o, 8+o, 11+o, 15+o), fill=fill, outline=fg, width=1)
    return im

def hexc(p):
    return "#%02x%02x%02x" % p[:3]

def write_xpm(path, top, bottom):
    palette = {}
    chars = ".#abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
    rows = []
    for im in (top, bottom):
        for y in range(S):
            row = ""
            for x in range(S):
                p = im.getpixel((x, y))
                key = "None" if p[3] < 96 else hexc(p)
                if key not in palette:
                    palette[key] = chars[len(palette)]
                row += palette[key]
            rows.append(row)
    with open(path, "w") as f:
        f.write("/* XPM */\nstatic char *azatoth_button[] = {\n")
        f.write("/* width height num_colors chars_per_pixel */\n")
        f.write('"%d %d %d 1",\n' % (S, 2*S, len(palette)))
        f.write("/* colors */\n")
        for k, c in palette.items():
            f.write('"%s c %s",\n' % (c, k))
        f.write("/* pixels */\n")
        f.write(",\n".join('"%s"' % r for r in rows))
        f.write("\n};\n")

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
sheet = []
for kind in ("close", "maximize", "restore", "minimize"):
    for state in ("A", "I", "O"):
        top = render(kind, state, False)
        bot = render(kind, state, True)
        write_xpm(os.path.join(out, f"{kind}{state}.xpm"), top, bot)
        sheet.append((kind, state, top))
canvas = Image.new("RGB", (4*(S+4)+8, 3*(S+4)+8), "#1e293b")
d = ImageDraw.Draw(canvas)
for i, (kind, state, top) in enumerate(sheet):
    row = i // 4
    d.rectangle((0, row*(S+4)+4, canvas.width, row*(S+4)+S+8), fill="#1e293b" if state != "I" else "#141a23")
for i, (kind, state, top) in enumerate(sheet):
    col = i % 4; row = i // 4
    canvas.paste(top, (col*(S+4)+6, row*(S+4)+6), top)
canvas = canvas.resize((canvas.width*4, canvas.height*4), Image.NEAREST)
canvas.save(os.path.join(out, "apercu-icones.png"))
print("ok", len(sheet))
