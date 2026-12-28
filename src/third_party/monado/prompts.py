# SPDX-License-Identifier: GPL-3.0-or-later
# Native Monado Next 0.1.7 prompt painter; see NOTICE.md.
import math
from functools import lru_cache

LETTERING = {
    "A": "062046 1333", "B": "06003041423303 03334445361606",
    "C": "4130100105103645", "D": "06003041453606", "E": "40000646 0343",
    "F": "400006 0343", "G": "41301001051036454323", "H": "0006 4046 0343",
    "I": "0040 2026 0646", "J": "0040 4045351505", "K": "0006 400346",
    "L": "000646", "M": "0600224046", "N": "06004640", "O": "103041453616050110",
    "P": "06003041423303", "Q": "103041453616050110 2446", "R": "06003041423303 2346",
    "S": "413010010213334435260605", "T": "0040 2026", "U": "000515354540",
    "V": "002640", "W": "0016243640", "X": "0046 4006", "Y": "002340 2326",
    "Z": "00400646", "0": "103041453616050110", "1": "012026 0646",
    "2": "01103041420646", "3": "0110304142334345361605", "4": "300444 4046",
    "5": "400003234445361605", "6": "4130100105103645443303", "7": "004016",
    "8": "1030414233030210 033344453616050403", "9": "433313020110304145361605",
    "+": "0343 2125", "-": "0343", ".": "2626", "/": "0640", "?": "01103041422224 2626",
}

FACE_COLORS = {
    "playstation": {"@cross": (113, 185, 255), "@circle": (255, 111, 127),
                    "@square": (244, 150, 224), "@triangle": (105, 238, 193)},
    "xbox": {"A": (143, 233, 106), "B": (255, 110, 112),
             "X": (112, 183, 255), "Y": (255, 217, 101)},
    "keyboard": {},
}

ACCENTS = {"playstation": (139, 175, 220), "xbox": (151, 197, 145), "keyboard": (119, 211, 238)}

INK = (248, 250, 255)

DIRECTIONS = {"@up": (0, -1), "@down": (0, 1), "@left": (-1, 0), "@right": (1, 0)}

def rounded_box(x, y, half_width, half_height, radius):
    dx = max(abs(x) - half_width + radius, 0)
    dy = max(abs(y) - half_height + radius, 0)
    return dx * dx + dy * dy <= radius * radius

def stroke(x, y, start, end, width):
    vx, vy = end[0] - start[0], end[1] - start[1]
    dx, dy = x - start[0], y - start[1]
    length = vx * vx + vy * vy
    t = max(0, min(1, (dx * vx + dy * vy) / length)) if length else 0
    return (dx - vx * t) ** 2 + (dy - vy * t) ** 2 <= width * width

@lru_cache(maxsize=128)
def letter_paths(label, width, height):
    label = label[:6].upper()
    advance = 6.2
    scale = min(height / 6, width / (len(label) * advance - 2.2))
    segments = []
    for i, char in enumerate(label):
        origin = (i - (len(label) - 1) / 2) * advance - 2
        for path in LETTERING.get(char, LETTERING["?"]).split():
            points = [((int(px) + origin) * scale, (int(py) - 3) * scale)
                      for px, py in zip(path[::2], path[1::2])]
            segments.extend(zip(points, points[1:]))
    return max(.017, scale * .58), segments

def lettering(x, y, label, width=.57, height=.32):
    if abs(x) > width / 2 + .04 or abs(y) > height / 2 + .04:
        return False
    weight, segments = letter_paths(label, width, height)
    return any(stroke(x, y, start, end, weight) for start, end in segments)

def shell(x, y, width, height, radius, accent):
    if not rounded_box(x, y, width, height, radius):
        return (5, 9, 17, 210) if rounded_box(x, y - .018, width + .026, height + .028, radius + .025) else (0, 0, 0, 0)
    if not rounded_box(x, y, width - .031, height - .031, radius - .021):
        return (*accent, 255)
    shade = round(30 - y * 18)
    return (shade - 8, shade - 3, shade + 7, 255)

def arrow(x, y, direction):
    dx, dy = direction
    forward = x * dx + y * dy
    across = x * dy - y * dx
    return -.15 <= forward <= .17 and abs(across) <= (.20 - forward) * .64

def glyph_pixel(x, y, label, style):
    accent = ACCENTS[style]
    if label.startswith("@keys:"):
        for key, (cx, cy) in zip(label[6:], ((0, -.143), (-.277, .143), (0, .143), (.277, .143))):
            px, py = x - cx, y - cy
            if abs(px) <= .138 and abs(py) <= .138:
                if lettering(px, py, key, .116, .122):
                    return (*INK, 255)
                return shell(px, py, .124, .124, .048, accent)
        return (0, 0, 0, 0)
    if label.startswith(("@mouse", "@wheel")):
        bg = shell(x, y, .27, .403, .208, accent)
        if rounded_box(x, y + .14, .196, .204, .15):
            if label == "@mouse1" and x < -.032 or label == "@mouse3" and x > .032:
                return (*accent, 255)
            if (label == "@mouse2" or label.startswith("@wheel")) and rounded_box(x, y + .17, .043, .091, .035):
                return (*INK, 255)
            if abs(x) < .017 or abs(y - .043) < .016:
                return (7, 12, 22, 255)
        if label.startswith("@wheel") and arrow(x * 2.1, (y - .17) * 2.1, DIRECTIONS["@" + label[6:]]):
            return (*accent, 255)
        return bg
    if label in DIRECTIONS:
        if style == "keyboard":
            return (*INK, 255) if arrow(x, y, DIRECTIONS[label]) else shell(x, y, .37, .32, .11, accent)
        dx, dy = DIRECTIONS[label]
        dpad = (rounded_box(x, y, .405, .15, .08) or rounded_box(x, y, .15, .405, .08))
        if not dpad:
            return (0, 0, 0, 0)
        if arrow((x - dx * .237) * 1.8, (y - dy * .237) * 1.8, (dx, dy)):
            return (*INK, 255)
        return (*(accent if x * dx + y * dy > .105 else (39, 49, 64)), 255)
    if label.startswith("@stick"):
        if lettering(x, y, label[-1], .24, .28):
            return (*INK, 255)
        if .260 <= math.hypot(x, y) <= .294:
            return (*accent, 255)
        return shell(x, y, .397, .397, .397, accent)
    if label in FACE_COLORS[style]:
        color = FACE_COLORS[style][label]
        if label == "@cross":
            mark = stroke(x, y, (-.143, -.143), (.143, .143), .038) or stroke(x, y, (-.143, .143), (.143, -.143), .038)
        elif label == "@circle":
            mark = .140 <= math.hypot(x, y) <= .222
        elif label == "@square":
            mark = rounded_box(x, y, .183, .183, .037) and not rounded_box(x, y, .111, .111, .015)
        elif label == "@triangle":
            top, left, right = (0, -.207), (-.194, .155), (.194, .155)
            mark = any(stroke(x, y, a, b, .037) for a, b in ((top, left), (top, right), (left, right)))
        else:
            mark = lettering(x, y, label, .39, .38)
        return (*color, 255) if mark else shell(x, y, .402, .402, .402, accent)
    if label in {"@menu", "@view", "@create"}:
        if label == "@menu":
            mark = abs(x) < .174 and min(abs(y - k) for k in (-.125, 0, .125)) < .027
        elif label == "@view":
            mark = any(.076 < max(abs(x - k), abs(y + k)) < .117 for k in (-.067, .067))
        else:
            mark = any(stroke(x, y, (k * .063, .045), (k * .164, -.15 + abs(k) * .063), .027)
                       for k in (-1, 0, 1))
        return (*INK, 255) if mark else shell(x, y, .413, .272, .125, accent)
    width = min(.415, .290 + .022 * (len(label) - 1)) if style == "keyboard" else .324
    if lettering(x, y, label, min(width * 1.42, .65), .30):
        return (*INK, 255)
    return shell(x, y, width, .305 if style == "keyboard" else .285, .095, accent)

@lru_cache(maxsize=128)
def icon(style, label, width, height):
    # Sample in pixel space, and blend edges with premultiplied coverage.
    scale = min(width, height)
    pixels = []
    for y in range(height):
        for x in range(width):
            samples = [glyph_pixel((x + dx - width / 2) / scale, (y + dy - height / 2) / scale, label, style)
                       for dx, dy in ((.25, .25), (.25, .75), (.75, .25), (.75, .75))]
            alpha = sum(p[3] for p in samples)
            rgb = tuple(round(sum(p[c] * p[3] for p in samples) / alpha) if alpha else 0 for c in range(3))
            pixels.append((*rgb, round(alpha / 4)))
    return pixels
