#!/usr/bin/env python3
"""Colour-vision check for the HUD palettes (plan G15).

Simulates protanopia and deuteranopia (Machado et al. 2009, severity 1.0, in linear RGB) and reports the CIE76 colour
distance between each pair of the good / warning / bad colours. A distance under 20 means the pair is easy to confuse.
Exit status 1 when the colour-blind palette has a pair under the limit.
"""
import itertools
import sys

LIMIT = 20.0
PALETTES = {
    "default": {"good": (40, 225, 90), "warn": (255, 180, 30), "bad": (255, 45, 45)},
    "colour-blind": {"good": (0, 114, 178), "warn": (240, 228, 66), "bad": (213, 94, 0)},
}
SIM = {
    "protanopia": ((0.152286, 1.052583, -0.204868), (0.114503, 0.786281, 0.099216), (-0.003882, -0.048116, 1.051998)),
    "deuteranopia": ((0.367322, 0.860646, -0.227968), (0.280085, 0.672501, 0.047413), (-0.011820, 0.042940, 0.968881)),
}


def to_linear(c):
    c /= 255.0
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def to_srgb(v):
    v = min(1.0, max(0.0, v))
    return 12.92 * v if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055


def simulate(rgb, kind):
    lin = [to_linear(c) for c in rgb]
    m = SIM[kind]
    return tuple(255 * to_srgb(sum(m[r][i] * lin[i] for i in range(3))) for r in range(3))


def lab(rgb):
    r, g, b = (to_linear(c) for c in rgb)
    x = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047
    y = 0.2126 * r + 0.7152 * g + 0.0722 * b
    z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883
    f = lambda t: t ** (1 / 3) if t > 0.008856 else 7.787 * t + 16 / 116
    fx, fy, fz = f(x), f(y), f(z)
    return 116 * fy - 16, 500 * (fx - fy), 200 * (fy - fz)


def distance(a, b):
    return sum((p - q) ** 2 for p, q in zip(lab(a), lab(b))) ** 0.5


def worst_pair(palette):
    """The smallest distance between any two colours, under normal vision and both simulations."""
    worst = (1e9, "", "")
    for kind in ("normal", "protanopia", "deuteranopia"):
        view = {k: (v if kind == "normal" else simulate(v, kind)) for k, v in palette.items()}
        for (n1, c1), (n2, c2) in itertools.combinations(view.items(), 2):
            d = distance(c1, c2)
            if d < worst[0]:
                worst = (d, f"{n1}/{n2}", kind)
    return worst


def main():
    failed = False
    for name, pal in PALETTES.items():
        d, pair, kind = worst_pair(pal)
        ok = d >= LIMIT
        print(f"{name:13s} closest pair {pair} under {kind}: {d:5.1f}  {'ok' if ok else 'TOO CLOSE'}")
        if name == "colour-blind" and not ok:
            failed = True
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
