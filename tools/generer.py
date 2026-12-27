#!/usr/bin/env python3
"""Remet à jour les textes et largeurs intégrés dans mivuu_textes.py, d'après source/lang.c et la police."""
import ast
import glob
import os
import re
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MARK = "générés par tools/generer.py\n"
STR = r'"((?:[^"\\]|\\.)*)"'
PARTS = (("ui_edit", "Textuu"), ("ui_notes", "Notuu"), ("ui_music", "Musique"), ("ui_cloud", "Carduu / Pulsuu"), ("cloud", "Carduu / Pulsuu"), ("juxt", "Juxt"),
         ("discord", "Discord"), ("update", "Mise à jour"), ("titles", "Accueil"), ("friends", "Amis"))


def plain(s):
    return s.replace('\\"', '"').replace("\\\\", "\\")


def widths(path):
    d = open(path, "rb").read()
    glyph, adv = {}, {}
    i = d.find(b"CMAP")
    while i != -1:
        first, last, how = struct.unpack("<HHH", d[i + 8:i + 14])
        at = i + 20
        if how == 0:
            o = struct.unpack("<H", d[at:at + 2])[0]
            glyph.update({c: c - first + o for c in range(first, last + 1)})
        elif how == 1:
            for k in range(last - first + 1):
                g = struct.unpack("<H", d[at + 2 * k:at + 2 * k + 2])[0]
                if g != 0xFFFF:
                    glyph[first + k] = g
        else:
            for k in range(struct.unpack("<H", d[at:at + 2])[0]):
                c, g = struct.unpack("<HH", d[at + 2 + 4 * k:at + 6 + 4 * k])
                glyph[c] = g
        i = d.find(b"CMAP", i + 4)
    i = d.find(b"CWDH")
    while i != -1:
        first, last = struct.unpack("<HH", d[i + 8:i + 12])
        for g in range(first, last + 1):
            adv[g] = d[i + 16 + 3 * (g - first) + 2]
        i = d.find(b"CWDH", i + 4)
    return {chr(c): adv[g] for c, g in sorted(glyph.items()) if c >= 32 and g in adv and not 0xE000 <= c < 0xF900 and c != 0xFFFF}


def main():
    where = {}
    for name, part in PARTS:
        for s in re.findall(STR, open(os.path.join(ROOT, "source", name + ".c"), encoding="utf-8").read()):
            where.setdefault(plain(s), part)
    main_c = {plain(s) for s in re.findall(STR, open(os.path.join(ROOT, "source", "main.c"), encoding="utf-8").read())}
    src = open(os.path.join(ROOT, "source", "lang.c"), encoding="utf-8").read()
    base = [tuple(map(plain, t)) for t in re.findall(r"\{ \{ %s, %s, %s \} \}" % (STR, STR, STR), src)]
    rows = [("Général" if de in main_c else where.get(de, "Général"), de, en, fr) for de, en, fr in base]
    w = {}
    for c, n in widths(os.path.join(ROOT, "romfs", "normal.bcfnt")).items():
        w.setdefault(n, []).append(c)
    path = os.path.join(ROOT, "tools", "mivuu_textes.py")
    s = open(path, encoding="utf-8").read()
    s = s[:s.index(MARK) + len(MARK)]
    s += "BASE = [  # partie, allemand (sert de clé), anglais, français\n" + "".join("    %r,\n" % (r,) for r in rows) + "]\n"
    s += "WIDTHS = {c: n for n, chars in {\n" + "".join("    %d: %r,\n" % (n, "".join(w[n])) for n in sorted(w)) + "}.items() for c in chars}\n\n"
    s += '\nif __name__ == "__main__":\n    window = tk.Tk()\n    App(window)\n    window.mainloop()\n'
    ast.parse(s)
    open(path, "w", encoding="utf-8", newline="\n").write(s)
    print(len(rows), "textes,", sum(map(len, w.values())), "caractères")


if __name__ == "__main__":
    main()
