#!/usr/bin/env python3
"""Convertit les captures PPM (P6) du harnais hôte en PNG (stdlib uniquement)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pngutil import write_png


def read_ppm(path):
    data = open(path, "rb").read()
    # En-tête P6 : magic, largeur, hauteur, maxval (séparés par des blancs)
    tokens = []
    i = 0
    while len(tokens) < 4:
        while i < len(data) and data[i:i + 1].isspace():
            i += 1
        if data[i:i + 1] == b"#":
            while i < len(data) and data[i:i + 1] != b"\n":
                i += 1
            continue
        j = i
        while j < len(data) and not data[j:j + 1].isspace():
            j += 1
        tokens.append(data[i:j])
        i = j
    assert tokens[0] == b"P6", "format PPM non supporté"
    w, h, maxv = int(tokens[1]), int(tokens[2]), int(tokens[3])
    assert maxv == 255
    i += 1  # unique blanc après maxval
    rgb = data[i:i + w * h * 3]
    assert len(rgb) == w * h * 3, (len(rgb), w, h)
    rgba = bytearray(w * h * 4)
    rgba[0::4] = rgb[0::3]
    rgba[1::4] = rgb[1::3]
    rgba[2::4] = rgb[2::3]
    rgba[3::4] = b"\xff" * (w * h)
    return w, h, bytes(rgba)


def convert(src, dst):
    w, h, rgba = read_ppm(src)
    write_png(dst, w, h, rgba)
    return w, h


def main():
    args = sys.argv[1:]
    if not args:
        print("usage : ppm2png.py <entree.ppm|dossier> [sortie.png|dossier]")
        return 1
    src = args[0]
    dst = args[1] if len(args) > 1 else None
    if os.path.isdir(src):
        outdir = dst or src
        os.makedirs(outdir, exist_ok=True)
        n = 0
        for name in sorted(os.listdir(src)):
            if not name.lower().endswith(".ppm"):
                continue
            s = os.path.join(src, name)
            d = os.path.join(outdir, os.path.splitext(name)[0] + ".png")
            w, h = convert(s, d)
            print(f"  {name} -> {os.path.basename(d)} ({w}x{h})")
            n += 1
        print(f"{n} capture(s) convertie(s)")
        return 0
    if dst is None:
        dst = os.path.splitext(src)[0] + ".png"
    w, h = convert(src, dst)
    print(f"{src} -> {dst} ({w}x{h})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
