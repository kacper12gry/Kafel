#!/usr/bin/env python3
"""Zmyślone pliki do zrzutów z programami (scripts/zrzuty.sh): krajobrazy rysowane tutaj, teksty, katalogi. zrzuty-dane.py KATALOG"""
import json, math, os, random, sys
from PIL import Image, ImageDraw, ImageFilter

root = sys.argv[1]
for d in ("Pobrane", "Muzyka", "Wideo", "Projekty/kafel/src", "Obrazy/Góry", "Dokumenty/Umowy"): os.makedirs(os.path.join(root, d), exist_ok=True)


def landscape(name, seed, sky, hills, sun, size=(1920, 1200)):
    r = random.Random(seed); w, h = size[0] * 2, size[1] * 2
    im = Image.new("RGB", (1, h)); mix = lambda a, b, t: tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))
    for y in range(h): im.putpixel((0, y), mix(sky[0], sky[1], min(1, y / h * 1.5)))
    im = im.resize((w, h))
    x, y, s = int(w * sun[0]), int(h * sun[1]), int(h * 0.055)
    glow = Image.new("L", (w, h), 0); ImageDraw.Draw(glow).ellipse((x - 4 * s, y - 4 * s, x + 4 * s, y + 4 * s), fill=120)
    im.paste(Image.new("RGB", (w, h), sun[2]), (0, 0), glow.resize((w // 8, h // 8)).filter(ImageFilter.GaussianBlur(s / 6)).resize((w, h)))
    d = ImageDraw.Draw(im); d.ellipse((x - s, y - s, x + s, y + s), fill=sun[2])
    n = 6
    for k in range(n):                                          # pasma gór, każde bliższe ciemniejsze i niżej
        t = k / (n - 1); base = h * (0.50 + 0.42 * t); amp = h * (0.17 - 0.10 * t)
        waves = [(r.uniform(0.5, 1.4) * 2 ** o, r.uniform(0, 7), 0.5 ** o) for o in range(8)]
        top = lambda px: base - amp * sum(a * (1 - 2 * abs(math.sin(px / w * f * 3 + p))) for f, p, a in waves) * 0.62
        d.polygon([(0, h)] + [(px, top(px)) for px in range(0, w + 8, 8)] + [(w, h)], fill=mix(hills[0], hills[1], t))
    im.resize(size, Image.LANCZOS).save(os.path.join(root, "Obrazy/Góry", name), quality=92)


landscape("Świt w Tatrach.jpg", 5, ((58, 44, 110), (255, 178, 120)), ((176, 120, 150), (32, 22, 58)), (0.68, 0.36, (255, 236, 190)))
landscape("Bieszczady.jpg", 11, ((70, 140, 200), (214, 236, 244)), ((140, 180, 190), (24, 66, 52)), (0.25, 0.2, (255, 252, 230)))
landscape("Noc na przełęczy.jpg", 23, ((8, 10, 34), (60, 70, 130)), ((70, 78, 130), (8, 10, 26)), (0.78, 0.2, (232, 236, 255)))
landscape("Jesień.jpg", 31, ((150, 90, 60), (252, 214, 150)), ((206, 140, 90), (70, 30, 20)), (0.4, 0.3, (255, 240, 200)))
landscape("Mgła.jpg", 47, ((150, 164, 176), (228, 232, 234)), ((186, 196, 202), (62, 78, 88)), (0.6, 0.25, (250, 250, 246)))
landscape("Zachód.jpg", 58, ((60, 20, 70), (240, 100, 80)), ((150, 60, 90), (28, 10, 34)), (0.5, 0.42, (255, 214, 150)))


def text(path, body):
    with open(os.path.join(root, path), "w", encoding="utf-8") as f: f.write(body)


text("Lista zakupów.txt", "Chleb\nMasło\nKawa\nJabłka\n")
text("Dokumenty/Umowy/Najem.txt", "Umowa najmu\n")
text("Dokumenty/Plan wycieczki.md", """# Trzy dni w górach

## Dzień 1 – dojazd i pierwszy szlak

Pociąg o **7:40**, przesiadka w Krakowie. Po południu krótka trasa
nad staw, żeby rozchodzić nogi.

- mapa i *naładowany* telefon
- kurtka, nawet jeśli świeci słońce
- kanapki i dwa litry wody

## Dzień 2 – przełęcz

Wyjście przed świtem. Zdjęcia robimy przy `ISO 100`, ze statywu.

> Kto wcześnie wstaje, ten ma szlak dla siebie.

## Dzień 3 – powrót

1. śniadanie w schronisku
2. zejście doliną
3. pociąg o 17:15
""")
text("Projekty/kafel/README.md", "# Projekt\n"); text("Projekty/kafel/CMakeLists.txt", "project(przyklad)\n"); text("Projekty/kafel/src/main.cpp", "int main() { return 0; }\n")
text("Projekty/kafel/build.sh", "#!/bin/sh\n"); os.chmod(os.path.join(root, "Projekty/kafel/build.sh"), 0o755)
text(".bashrc", "PS1='\\[\\e[1;32m\\]ania@kafel\\[\\e[0m\\]:\\[\\e[1;34m\\]\\w\\[\\e[0m\\]\\$ '\nalias ls='ls --color=auto'\n"
     "PROMPT_COMMAND='printf \"\\e]0;%s\\a\" \"${PWD/#$HOME/\\~}\"'\ncd Projekty/kafel\n")
os.makedirs(os.path.join(root, ".config/kafel")); text(".config/user-dirs.dirs", 'XDG_PICTURES_DIR="$HOME/Obrazy"\n')
tiles = lambda *t: [{"id": i, "size": s, "x": x, "y": y} for i, s, x, y in t]      # x, y: kratka w grupie (qml/layout.js)
text(".config/kafel/start.json", json.dumps({"settings": {"desktopTile": True}, "groups": [
    {"name": "Codzienne", "width": 6, "tiles": tiles(
        ("live:desktop", "wide", 0, 0), ("live:calendar", "medium", 4, 0), ("live:clock", "wide", 0, 2), ("org.mozilla.firefox", "medium", 4, 2),
        ("kafel-pliki", "medium", 0, 4), ("kafel-edytor", "medium", 2, 4), ("kafel-terminal", "medium", 4, 4))},
    {"name": "Obraz i dźwięk", "width": 6, "tiles": tiles(
        ("live:photos", "large", 0, 0), ("gimp", "medium", 4, 0), ("org.kde.krita", "medium", 4, 2), ("kafel-zdjecia", "medium", 0, 4),
        ("org.kde.haruna", "medium", 2, 4), ("org.kde.elisa", "medium", 4, 4), ("blender", "medium", 0, 6))},
    {"name": "System", "width": 4, "tiles": tiles(("live:system", "wide", 0, 0), ("kafel-settings", "medium", 0, 2))}]}, ensure_ascii=False))
