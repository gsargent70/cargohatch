#!/usr/bin/env python3
"""The icons for retro computers' files (LOOK-11), in src/fileicons.

  tools/make-file-icons.py    writes them all again

Each is a thing such files come from (a disk, a tape, a cartridge, a
program on a screen) with the machine's colour on it. NAME.svg is for
large sizes, NAME-small.svg is drawn dot by dot for 16 pixels. Only shapes
Qt's SVG draws: no clips, masks, filters or text.
"""
import glob
import os

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "fileicons")

# Each machine's colour, a light and a dark shade of it.
MACHINES = {
    "commodore": ("#3f6fd8", "#99c1f1", "#254a9e"),
    "amiga": ("#e0393e", "#f8a5a5", "#a51d2d"),
    "atari": ("#e08a00", "#ffd58a", "#9c5a00"),
    "atarist": ("#2f9e4f", "#a3e0b1", "#1c6b34"),
    "ti99": ("#1597a5", "#9fe0e6", "#0c6570"),
    "nes": ("#c93a86", "#f4abd0", "#8a1f58"),
    "snes": ("#7c4dd8", "#cbb4f5", "#512b9c"),
    "spectrum": ("#26242e", "#8d8a96", "#17161c"),
    # For extensions more than one machine uses.
    "retro": ("#8a8792", "#dcdae0", "#5e5c64"),
}
RAINBOW = ("#e0393e", "#f5c211", "#33c25e", "#35b5e5")
ICONS = {
    "commodore": ("disk", "floppy", "tape", "cartridge", "program"),
    "amiga": ("floppy",),
    "atari": ("disk", "cartridge", "program"),
    "atarist": ("floppy", "program"),
    "ti99": ("disk", "cartridge"),
    "nes": ("nescart", "floppy"),
    "snes": ("snescart",),
    "spectrum": ("disk", "tape", "program"),
    "retro": ("disk", "tape"),
}
JACKET, EDGE, HOLE = "#55525f", "#a5a2ae", "#2b2933"
CASE, SHADE, LINE = "#d3cdc2", "#8a867e", "#a39c90"


def rect(x, y, w, h, fill, rx=0):
    return f'<rect x="{x}" y="{y}" width="{w}" height="{h}"' + (f' rx="{rx}"' if rx else "") + f' fill="{fill}"/>'


def circle(x, y, r, fill):
    return f'<circle cx="{x}" cy="{y}" r="{r}" fill="{fill}"/>'


def path(d, fill):
    return f'<path d="{d}" fill="{fill}"/>'


def stripes(machine, x, y, w, h):
    """The Spectrum's four colours, across the right of a label."""
    if machine != "spectrum":
        return ""
    each = w / 4
    return "".join(path(f"M{x + i * each + h / 2:g} {y}h{each:g}l{-h / 2:g} {h}h{-each:g}z", c) for i, c in enumerate(RAINBOW))


def disk(m):
    a, light, dark = MACHINES[m]
    return (path("M16 10h96a6 6 0 0 1 6 6v14h-6v14h6v68a6 6 0 0 1-6 6H16a6 6 0 0 1-6-6V16a6 6 0 0 1 6-6z", EDGE)
            + path("M17 14h94a3 3 0 0 1 3 3v9h-6v22h6v63a3 3 0 0 1-3 3H17a3 3 0 0 1-3-3V17a3 3 0 0 1 3-3z", JACKET)
            + rect(22, 20, 72, 30, a, 3) + stripes(m, 50, 20, 34, 30)
            + rect(28, 27, 60 if m != "spectrum" else 22, 5, "#fff", 2) + rect(28, 38, 42 if m != "spectrum" else 16, 5, "#fff", 2)
            + circle(64, 73, 17, HOLE) + circle(64, 73, 14, "#d5d3da") + circle(64, 73, 8, HOLE)
            + rect(57, 94, 14, 20, HOLE, 7) + rect(60, 97, 8, 14, "#b98a5e", 4))


def floppy(m):
    a, light, dark = MACHINES[m]
    return (path("M18 10h84l16 16v84a8 8 0 0 1-8 8H18a8 8 0 0 1-8-8V18a8 8 0 0 1 8-8z", dark)
            + path("M18 10h84l16 16v80a8 8 0 0 1-8 8H18a8 8 0 0 1-8-8V18a8 8 0 0 1 8-8z", a)
            + rect(34, 10, 58, 36, "#deddda", 3) + rect(34, 10, 58, 4, "#fff") + rect(70, 15, 14, 25, dark, 2)
            + rect(24, 60, 80, 54, "#fff", 4) + rect(24, 60, 80, 12, light, 4)
            + rect(34, 82, 60, 5, "#b5b3ba", 2) + rect(34, 96, 44, 5, "#b5b3ba", 2))


def tape(m):
    a, light, dark = MACHINES[m]
    return (rect(5, 24, 118, 82, EDGE, 8) + rect(9, 28, 110, 74, JACKET, 5)
            + rect(17, 35, 94, 50, a, 4) + rect(17, 35, 94, 13, "#fff", 4) + rect(24, 39, 56, 5, "#a5a2ae", 2)
            + stripes(m, 74, 48, 28, 37)
            + rect(30, 53, 68, 26, HOLE, 13) + circle(44, 66, 9, "#fff") + circle(84, 66, 9, "#fff")
            + circle(44, 66, 4, JACKET) + circle(84, 66, 4, JACKET)
            + path("M34 102l6-12h48l6 12z", EDGE) + circle(50, 97, 3, HOLE) + circle(78, 97, 3, HOLE))


def cartridge(m):
    a, light, dark = MACHINES[m]
    return (rect(26, 98, 76, 20, "#2b8a57") + "".join(rect(31 + i * 10, 102, 6, 16, "#f5c211") for i in range(7))
            + rect(12, 10, 104, 94, SHADE, 8) + rect(12, 10, 104, 90, CASE, 8)
            + rect(26, 32, 76, 58, a, 4) + rect(26, 32, 76, 14, light, 4)
            + circle(64, 68, 13, "#fff") + path("M59 60l14 8-14 8z", a)
            + "".join(rect(30 + i * 18, 17, 12, 6, LINE, 2) for i in range(4)))


def nescart(m):
    a, light, dark = MACHINES[m]
    return (rect(30, 106, 68, 12, "#2b8a57") + "".join(rect(35 + i * 10, 108, 6, 10, "#f5c211") for i in range(6))
            + rect(18, 8, 92, 104, SHADE, 5) + rect(18, 8, 92, 100, CASE, 5)
            + "".join(rect(24, 18 + i * 11, 16, 5, LINE, 1) for i in range(8))
            + rect(46, 8, 58, 74, a, 3) + rect(46, 8, 58, 14, light, 3) + rect(54, 32, 42, 6, "#fff", 2)
            + rect(54, 44, 28, 6, "#fff", 2) + path("M66 88h18l-9 12z", LINE))


def snescart(m):
    a, light, dark = MACHINES[m]
    return (rect(34, 92, 60, 16, "#2b8a57") + "".join(rect(38 + i * 9, 96, 5, 12, "#f5c211") for i in range(6))
            + rect(6, 30, 116, 68, SHADE, 8) + rect(6, 30, 116, 64, CASE, 8)
            + rect(24, 18, 80, 80, SHADE, 8) + rect(24, 18, 80, 76, CASE, 8)
            + "".join(rect(x, y, 10, 5, LINE, 1) for x in (10, 108) for y in (44, 56, 68, 80))
            + rect(32, 26, 64, 46, a, 6) + rect(32, 58, 64, 14, light, 6) + rect(40, 34, 48, 7, "#fff", 2)
            + rect(40, 46, 30, 6, "#fff", 2) + rect(44, 80, 40, 6, LINE, 3))


def program(m):
    a, light, dark = MACHINES[m]
    return (rect(44, 98, 40, 12, LINE) + rect(30, 108, 68, 10, CASE, 4)
            + rect(8, 10, 112, 92, SHADE, 10) + rect(8, 10, 112, 88, CASE, 10)
            + rect(17, 19, 94, 70, light, 5) + rect(26, 28, 76, 52, a, 2) + stripes(m, 60, 28, 26, 52)
            + rect(32, 35, 40 if m != "spectrum" else 24, 6, light, 1) + rect(32, 47, 56 if m != "spectrum" else 20, 6, light, 1)
            + rect(32, 60, 12, 14, "#fff"))


# 16 by 16 dots: e edge, j jacket, h hole, a l d the machine's colour, light
# and dark, w white, c case, s shade, n line, g and y the contacts, b the
# disk itself. r o v u are the Spectrum's four colours, others' a.
SMALL = {
    "disk": """
................
.eeeeeeeeeeeeee.
.ejjjjjjjjjjjje.
.ejaaaarovuajj..
.ejwwwarovuajj..
.ejaaaarovuajje.
.ejjjjjjjjjjjje.
.ejjjjwwwwjjjje.
.ejjjwwhhwwjjje.
.ejjjwwhhwwjjje.
.ejjjjwwwwjjjje.
.ejjjjjjjjjjjje.
.ejjjjjbbjjjjje.
.ejjjjjbbjjjjje.
.eeeeeeeeeeeeee.
................""",
    "floppy": """
................
.aaawwwwwwwaaa..
.aaawwwwddwaaaa.
.aaawwwwddwaaaa.
.aaawwwwddwaaaa.
.aaawwwwwwwaaaa.
.aaaaaaaaaaaaaa.
.aallllllllllaa.
.aawwwwwwwwwwaa.
.aawnnnnnnnnwaa.
.aawwwwwwwwwwaa.
.aawnnnnnnwwwaa.
.aawwwwwwwwwwaa.
.aawwwwwwwwwwaa.
.dddddddddddddd.
................""",
    "tape": """
................
................
.eeeeeeeeeeeeee.
eejjjjjjjjjjjjee
ejwwwwwwwwwwwwje
ejaaaaaaaroovvje
ejahhhhhhhhhhvje
ejahwwhjjhwwhuje
ejahwwhjjhwwhuje
ejahhhhhhhhhhaje
ejaaaaaaaaaaaaje
ejjjjjjjjjjjjjje
ejjjjeeeeeejjjje
.eeeeeeeeeeeeee.
................
................""",
    "cartridge": """
................
..cccccccccccc..
.cccccccccccccc.
.ccncncccncnccc.
.cccccccccccccc.
.ccllllllllllcc.
.ccaaaaaaaaaacc.
.ccaaawaaaaaacc.
.ccaaawwwaaaacc.
.ccaaawwwwaaacc.
.ccaaawwwaaaacc.
.ccaaawaaaaaacc.
.cccccccccccccc.
.ssssssssssssss.
...ygygygygyg...
...ygygygygyg...""",
    "nescart": """
................
..cccclllllllc..
..cnncaaaaaaac..
..ccccawwwwwac..
..cnncaaaaaaac..
..ccccawwwaaac..
..cnncaaaaaaac..
..ccccaaaaaaac..
..cnncaaaaaaac..
..ccccaaaaaaac..
..cnnccccccccc..
..ccccccnnnccc..
..cccccccncccc..
..ssssssssssss..
....ygygygyg....
................""",
    "snescart": """
................
................
...cccccccccc...
cccccccccccccccc
cnccaaaaaaaaccnc
ccccawwwwwwacccc
cnccaaaaaaaaccnc
ccccawwwaaaacccc
cnccaaaaaaaaccnc
ccccllllllllcccc
cccccccccccccccc
cccccnnnnnnccccc
ssssssssssssssss
....ygygygyg....
....ygygygyg....
................""",
    "program": """
................
.cccccccccccccc.
.cllllllllllllc.
.claaaaaaaaaalc.
.clawwwwarovalc.
.claaaaaarovalc.
.clawwaaarovalc.
.clawwaaarovalc.
.claaaaaaaaaalc.
.cllllllllllllc.
.cccccccccccccc.
.ssssssssssssss.
......nnnn......
....cccccccc....
................
................""",
}


def small(shape, m):
    a, light, dark = MACHINES[m]
    colours = dict(e=EDGE, j=JACKET, h=HOLE, a=a, l=light, d=dark, w="#fff", c=CASE, s=SHADE, n=LINE, g="#2b8a57", y="#f5c211",
                   b="#b98a5e", **{k: c if m == "spectrum" else a for k, c in zip("rovu", RAINBOW)})
    rows = SMALL[shape].strip("\n").split("\n")
    if len(rows) != 16 or any(len(r) != 16 for r in rows):
        raise SystemExit(f"{shape}: not 16 by 16: {[len(r) for r in rows]}")
    out = ""
    for y, row in enumerate(rows):
        x = 0
        while x < 16:
            n = 1
            while x + n < 16 and row[x + n] != "." and row[x] != "." and colours[row[x + n]] == colours[row[x]]:
                n += 1
            if row[x] != ".":
                out += rect(x, y, n, 1, colours[row[x]])
            x += n
    return out


def write(name, side, body):
    with open(os.path.join(OUT, name + ".svg"), "w", encoding="utf-8") as f:
        f.write(f'<svg xmlns="http://www.w3.org/2000/svg" width="{side}" height="{side}" viewBox="0 0 {side} {side}">{body}</svg>\n')


def main():
    os.makedirs(OUT, exist_ok=True)
    for old in glob.glob(os.path.join(OUT, "*.svg")):
        os.remove(old)
    for machine, shapes in ICONS.items():
        for shape in shapes:
            name = f"{machine}-{ {'nescart': 'cartridge', 'snescart': 'cartridge'}.get(shape, shape) }"
            write(name, 128, globals()[shape](machine))
            write(name + "-small", 16, small(shape, machine))


if __name__ == "__main__":
    main()
