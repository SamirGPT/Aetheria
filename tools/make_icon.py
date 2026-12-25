#!/usr/bin/env python3
"""Génère l'icône procédurale d'Aetheria (aucun asset externe)."""
import math, os, random, sys
sys.path.insert(0, os.path.dirname(__file__))
from pngutil import write_png

S = 192
random.seed(0xA37E21A)  # icône reproductible
px = bytearray(S * S * 4)

def put(x, y, r, g, b, a=255):
    if 0 <= x < S and 0 <= y < S:
        o = (y * S + x) * 4
        px[o:o+4] = bytes((max(0,min(255,int(r))), max(0,min(255,int(g))), max(0,min(255,int(b))), a))

# Fond : dégradé crépusculaire avec halo
for y in range(S):
    t = y / (S - 1)
    for x in range(S):
        u = x / (S - 1)
        r = 8 + 30 * (1 - t) + 12 * u
        g = 26 + 52 * (1 - t) + 10 * (1 - abs(u - .5) * 2)
        b = 38 + 56 * (1 - t) + 18 * (1 - abs(u - .5) * 2)
        dx, dy = x - S * 0.5, y - S * 0.42
        d = math.hypot(dx, dy) / S
        halo = max(0.0, 1.0 - d * 2.2) ** 2
        r += 95 * halo; g += 70 * halo; b += 12 * halo
        # étoiles
        if random.random() < 0.0009 and halo < 0.2:
            r += 95; g += 100; b += 110
        put(x, y, r, g, b)

# Anneau d'écho
def ring_segment(cx, cy, rx, ry, col, w=3, a0=0, a1=2*math.pi):
    steps = int(360 * abs(a1 - a0) / (2 * math.pi)) + 20
    for i in range(steps):
        t = a0 + (a1 - a0) * i / steps
        for o in range(-w, w + 1):
            x = int(cx + (rx + o) * math.cos(t)); y = int(cy + (ry + o) * math.sin(t))
            if 0 <= x < S and 0 <= y < S:
                o4 = (y * S + x) * 4
                if px[o4 + 3] == 255:
                    put(x, y, col[0], col[1], col[2])
ring_segment(S/2, S*0.66, 64, 18, (255, 190, 80), 2)
ring_segment(S/2, S*0.66, 74, 22, (45, 190, 170), 1)

# Sol voxel lointain
for x in range(S):
    h = int(4 * math.sin(x * 0.09) + 2 * math.sin(x * 0.23 + 1.2)) + 8
    for y in range(S - h, S):
        edge = max(0, 1 - (S - y) * 0.12)
        put(x, y, 9 + 16 * edge, 44 + 24 * edge, 42 + 18 * edge)

# Cube isométrique central (herbe + terre + veine de sève)
C = (S * 0.5, S * 0.50)
R = 48.0
def iso(px_, py_, pz_):
    # Coordonnées cube [-1,1]^3 -> écran (projection isométrique simple)
    sx = C[0] + (px_ - pz_) * R * 0.72
    sy = C[1] + (px_ + pz_) * R * 0.36 - py_ * R * 0.82
    return sx, sy

def poly(pts, col, jitter=0.0, seed=0):
    rnd = random.Random(seed)
    minx = int(min(p[0] for p in pts)); maxx = int(max(p[0] for p in pts)) + 1
    miny = int(min(p[1] for p in pts)); maxy = int(max(p[1] for p in pts)) + 1
    n = len(pts)
    for y in range(miny, maxy):
        for x in range(minx, maxx):
            inside = False; j = n - 1
            for i in range(n):
                xi, yi = pts[i]; xj, yj = pts[j]
                if ((yi > y) != (yj > y)) and (x < (xj - xi) * (y - yi) / (yj - yi + 1e-9) + xi):
                    inside = not inside
                j = i
            if inside:
                jit = (rnd.random() - 0.5) * jitter
                put(x, y, col[0] + jit, col[1] + jit, col[2] + jit)

# Faces : dessus, gauche, droite
top = [iso(-1, 1, -1), iso(1, 1, -1), iso(1, 1, 1), iso(-1, 1, 1)]
left = [iso(-1, 1, 1), iso(1, 1, 1), iso(1, -1, 1), iso(-1, -1, 1)]
right = [iso(1, 1, -1), iso(1, 1, 1), iso(1, -1, 1), iso(1, -1, -1)]
# ombre portée
poly([(C[0] - 70, C[1] + 46), (C[0], C[1] + 82), (C[0] + 74, C[1] + 44), (C[0], C[1] + 12)], (4, 14, 16), 6, 1)
poly(left, (86, 52, 38), 18, 2)
poly(right, (62, 36, 30), 16, 3)
poly(top, (36, 148, 124), 22, 4)
# bande d'herbe qui déborde
poly([iso(-1, 1, 1), iso(1, 1, 1), iso(1, 0.80, 1), iso(-1, 0.80, 1)], (28, 126, 108), 14, 5)
poly([iso(1, 1, -1), iso(1, 1, 1), iso(1, 0.80, 1), iso(1, 0.80, -1)], (22, 104, 94), 12, 6)
# veines de sève ambrées
for k in range(7):
    t = -0.75 + k * 0.25
    x, y = iso(1.0, 0.55 - abs(t) * 0.3 - 0.12 * (k % 3), t)
    for dx in range(-2, 3):
        for dy in range(-1, 3):
            put(int(x) + dx, int(y) + dy, 255, 186 + (k * 7) % 30, 70)
# cristal cyan émergeant du dessus
cx, cy = iso(0, 1, 0)
tip = (cx + 2, cy - 58)
poly([(cx - 13, cy), tip, (cx + 2, cy + 12), (cx - 4, cy - 2)], (105, 240, 228), 18, 7)
poly([(cx + 2, cy + 12), tip, (cx + 17, cy - 2), (cx + 4, cy - 2)], (34, 160, 158), 16, 8)
poly([(cx - 5, cy - 8), tip, (cx + 3, cy - 10)], (212, 255, 248), 0, 9)
# éclats lumineux
for dx, dy, r in [(-68, -46, 4), (58, -62, 5), (70, -24, 3), (-52, 18, 3), (-78, -10, 2), (30, -82, 2)]:
    for yy in range(-r, r + 1):
        for xx in range(-r, r + 1):
            if abs(xx) + abs(yy) <= r:
                put(int(C[0] + dx + xx), int(C[1] + dy + yy), 255, 205 + 30 * (r - abs(xx) - abs(yy)) // (r + 1), 105, 255)

out = sys.argv[1] if len(sys.argv) > 1 else "ic_launcher.png"
os.makedirs(os.path.dirname(out), exist_ok=True) if os.path.dirname(out) else None
write_png(out, S, S, bytes(px))
print("icône écrite:", out)
