#!/usr/bin/env python3
"""Draws the made-up holiday photos the demo screenshots show, as JPEGs.

    make-demo-photos.py FOLDER

Every picture is drawn here from simple shapes, so there's nobody's
photograph or artwork in the screenshots. Needs rsvg-convert and magick.
"""
import math
import os
import random
import subprocess
import sys

W, H = 1500, 1000


def sky(top, bottom, name="s"):
    return (f'<defs><linearGradient id="{name}" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="{top}"/>'
            f'<stop offset="1" stop-color="{bottom}"/></linearGradient></defs><rect width="{W}" height="{H}" fill="url(#{name})"/>')


def hills(rng, base, height, color, steps=7):
    points = [(i * W / steps, base - rng.random() * height) for i in range(steps + 1)]
    path = f"M0 {H} L0 {points[0][1]:.0f}"
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        path += f" C{x0 + W / steps / 2:.0f} {y0:.0f} {x1 - W / steps / 2:.0f} {y1:.0f} {x1:.0f} {y1:.0f}"
    return f'<path d="{path} L{W} {H} Z" fill="{color}"/>'


def sea(top, color, glints, rng, count=60):
    lines = "".join(
        f'<rect x="{rng.random() * W:.0f}" y="{top + (H - top) * (i / count) ** 1.4:.0f}" '
        f'width="{40 + 160 * i / count:.0f}" height="{2 + 5 * i / count:.1f}" rx="3" fill="{glints}" opacity=".35"/>'
        for i in range(count))
    return f'<rect y="{top}" width="{W}" height="{H - top}" fill="{color}"/>{lines}'


def cloud(x, y, s, color="#ffffff", opacity=.85):
    return (f'<g fill="{color}" opacity="{opacity}" transform="translate({x} {y}) scale({s})"><ellipse cx="0" cy="0" rx="90" ry="26"/>'
            f'<ellipse cx="-30" cy="-20" rx="42" ry="30"/><ellipse cx="25" cy="-28" rx="52" ry="38"/></g>')


def boat(x, y, s, hull, sail):
    return (f'<g transform="translate({x} {y}) scale({s})"><path d="M-70 0 L70 0 L48 34 L-50 34 Z" fill="{hull}"/>'
            f'<rect x="-3" y="-130" width="6" height="130" fill="#5b4636"/><path d="M8 -125 L8 -12 L66 -12 Z" fill="{sail}"/>'
            f'<path d="M-8 -105 L-8 -12 L-52 -12 Z" fill="{sail}" opacity=".8"/></g>')


def house(x, y, w, h, wall, roof):
    panes = "".join(f'<rect x="{x + w * .18 + c * w * .38:.0f}" y="{y - h + h * .2 + r * h * .34:.0f}" width="{w * .22:.0f}" '
                    f'height="{h * .18:.0f}" fill="#fff3c9"/>' for c in range(2) for r in range(2))
    return (f'<rect x="{x}" y="{y - h}" width="{w}" height="{h}" fill="{wall}"/>'
            f'<path d="M{x - 10} {y - h} L{x + w / 2} {y - h - w * .5} L{x + w + 10} {y - h} Z" fill="{roof}"/>{panes}')


def beach(r):
    umbrella = ('<g transform="translate(980 760) rotate(12)"><rect x="-5" y="-230" width="10" height="240" fill="#8a6a4a"/>'
                '<path d="M-170 -220 A170 130 0 0 1 170 -220 Z" fill="#e4572e"/><path d="M-60 -220 A60 130 0 0 1 60 -220 Z" fill="#fff4dc"/></g>')
    return (sky("#4fb3e8", "#d6f1fb") + '<circle cx="300" cy="190" r="70" fill="#fff2b0"/>' + cloud(820, 200, 1.6) + cloud(1250, 120, 1.1)
            + sea(470, "#1b9aaa", "#e8fbff", r) + f'<path d="M0 690 C400 620 800 760 {W} 660 L{W} {H} L0 {H} Z" fill="#f2d398"/>'
            + f'<path d="M0 690 C400 620 800 760 {W} 660" stroke="#fff" stroke-width="14" fill="none" opacity=".8"/>' + umbrella
            + '<rect x="760" y="800" width="170" height="60" rx="8" fill="#3d7ea6" transform="rotate(-4 760 800)"/>')


def harbour(r):
    colors = [("#e76f51", "#8d3b27"), ("#f4a261", "#a75c28"), ("#e9c46a", "#9c7a2b"), ("#8ab17d", "#4d6b43"), ("#7fb7be", "#3d6b73"), ("#d88c9a", "#8a4654")]
    row = "".join(house(90 + i * 225, 560, 170, 190 + r.random() * 120, *colors[i % 6]) for i in range(6))
    return (sky("#89c2d9", "#fbe8d3") + cloud(400, 140, 1.3) + hills(r, 420, 160, "#7d9d9c") + row + '<rect y="555" width="1500" height="40" fill="#6d5c4d"/>'
            + sea(595, "#2a6f97", "#d9f0ff", r) + boat(330, 760, 1.4, "#c1121f", "#fdf0d5") + boat(800, 700, 1, "#003049", "#ffffff") + boat(1180, 840, 1.8, "#386641", "#fff3c9"))


def lighthouse(r):
    stripes = "".join(f'<path d="M{1010 - i * 5} {330 + i * 95} L{1110 + i * 5} {330 + i * 95} L{1113 + i * 5} {378 + i * 95} L{1007 - i * 5} {378 + i * 95} Z" fill="#d62839"/>' for i in range(4))
    return (sky("#2b3a67", "#f7b267") + '<path d="M1060 270 L0 90 L0 330 Z" fill="#fff6c8" opacity=".35"/>' + cloud(350, 420, 1.5, "#f9c784", .6)
            + sea(600, "#274c77", "#ffd9a0", r) + '<path d="M760 1000 C800 760 900 690 1060 690 C1240 690 1330 780 1500 760 L1500 1000 Z" fill="#3a3f44"/>'
            + '<path d="M1010 330 L1110 330 L1132 700 L988 700 Z" fill="#fbf7ef"/>' + stripes
            + '<rect x="995" y="306" width="130" height="24" rx="5" fill="#2b2d42"/><rect x="1020" y="236" width="80" height="70" fill="#ffe9a3"/><path d="M1008 238 L1060 180 L1112 238 Z" fill="#d62839"/>')


def market(r):
    colors = ["#e63946", "#f4a261", "#2a9d8f", "#457b9d"]
    stalls = ""
    for i, c in enumerate(colors):
        x = 60 + i * 360
        awning = "".join(f'<path d="M{x + k * 50} 380 h50 v70 a25 25 0 0 1 -50 0 Z" fill="{c if k % 2 else "#fff8ea"}"/>' for k in range(6))
        fruit = "".join(f'<circle cx="{x + 28 + r.random() * 245:.0f}" cy="{640 - r.random() * 30:.0f}" r="17" fill="{r.choice(["#e63946", "#ffb703", "#80b918", "#fb8500"])}"/>' for _ in range(26))
        stalls += f'<rect x="{x + 8}" y="400" width="8" height="360" fill="#6b4f3a"/><rect x="{x + 284}" y="400" width="8" height="360" fill="#6b4f3a"/>{fruit}<rect x="{x}" y="645" width="300" height="130" fill="#a47148"/>{awning}'
    return sky("#f6d9a8", "#fdf3df") + "".join(house(40 + i * 290, 560, 230, 330, w, "#a44a3f") for i, w in enumerate(["#e8c9a0", "#d9ae94", "#cfd8c0", "#e6d5b8", "#d7bfae"])) + '<rect y="560" width="1500" height="440" fill="#cdb79e"/>' + stalls


def picnic(r):
    trees = "".join(f'<rect x="{x - 14}" y="430" width="28" height="170" fill="#6f4e37"/><circle cx="{x}" cy="380" r="{s}" fill="{c}"/>' for x, s, c in [(200, 130, "#4f8f46"), (390, 100, "#65a855"), (1270, 150, "#3f7d3c")])
    rug = "".join(f'<rect x="{c * 80}" y="{q * 50}" width="80" height="50" fill="{"#d62839" if (c + q) % 2 else "#fff4e6"}"/>' for c in range(6) for q in range(4))
    return (sky("#7cc6ee", "#eaf8ff") + cloud(760, 160, 1.5) + hills(r, 560, 120, "#9ccc7c") + trees + '<path d="M0 590 C500 540 1000 620 1500 570 L1500 1000 L0 1000 Z" fill="#7cb75f"/>'
            + f'<g transform="translate(520 720) skewX(-14)">{rug}</g><path d="M760 700 h150 l-18 90 h-114 Z" fill="#b07d46"/><path d="M775 700 a60 60 0 0 1 120 0" stroke="#8a5f33" stroke-width="12" fill="none"/>')


def sunset(r):
    return (sky("#41295a", "#ff9e6d") + '<circle cx="750" cy="560" r="130" fill="#ffd166"/>' + cloud(350, 300, 1.8, "#ffb4a2", .5) + cloud(1150, 230, 1.4, "#ffb4a2", .5)
            + hills(r, 590, 150, "#5c3d6e") + sea(600, "#7b3f61", "#ffd166", r, 90) + boat(1050, 700, 1.3, "#2b1b3d", "#3d2650"))


def tidepools(r):
    pools = "".join(f'<ellipse cx="{x}" cy="{y}" rx="{w}" ry="{w * .42:.0f}" fill="#2a9d8f"/><ellipse cx="{x - w * .2:.0f}" cy="{y - w * .1:.0f}" rx="{w * .5:.0f}" ry="{w * .12:.0f}" fill="#bdf2ea" opacity=".6"/>' for x, y, w in [(330, 700, 210), (860, 640, 150), (1180, 820, 250), (640, 890, 170)])
    star = lambda x, y, s, c: '<polygon points="' + " ".join(f"{x + (s if i % 2 == 0 else s * .42) * math.sin(i * math.pi / 5):.0f},{y - (s if i % 2 == 0 else s * .42) * math.cos(i * math.pi / 5):.0f}" for i in range(10)) + f'" fill="{c}"/>'
    return sky("#a8d8ea", "#f5fbff") + sea(380, "#3a86a8", "#ffffff", r) + '<path d="M0 520 C300 450 700 540 1500 470 L1500 1000 L0 1000 Z" fill="#6c5b52"/>' + pools + star(370, 700, 46, "#f3722c") + star(1120, 830, 60, "#f94144") + star(690, 890, 36, "#f9c74f")


def village(r):
    walls = ["#f1e3cb", "#e7cfae", "#f7efe0", "#dfc9b0"]
    rows = "".join(house(110 + i * 190 + j * 60, 640 + j * 130, 130, 120 + r.random() * 50, walls[(i + j) % 4], "#b5533c") for j in range(3) for i in range(7) if not (j == 1 and i == 3))
    church = '<rect x="720" y="430" width="90" height="270" fill="#fbf5e9"/><path d="M710 430 L765 290 L820 430 Z" fill="#6b4a56"/>'
    return sky("#8fc9f0", "#f4fbff") + cloud(300, 150, 1.3) + cloud(1200, 200, 1.5) + hills(r, 480, 260, "#7fa99b") + hills(r, 580, 140, "#8fbf71") + '<rect y="640" width="1500" height="360" fill="#9ac77d"/>' + church + rows


SCENES = {"beach": beach, "harbour": harbour, "lighthouse": lighthouse, "market": market, "picnic": picnic, "sunset": sunset, "tide-pools": tidepools, "village": village}

folder = sys.argv[1]
for name, draw in SCENES.items():
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">{draw(random.Random(name))}</svg>'
    png = subprocess.run(["rsvg-convert"], input=svg.encode(), stdout=subprocess.PIPE, check=True).stdout
    subprocess.run(["magick", "-", "-strip", "-quality", "93", os.path.join(folder, name + ".jpg")], input=png, check=True)
