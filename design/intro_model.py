"""SEIRO FLAG intro "S-Trace" (letter S, option A) -- reference model + preview renderer + C table generator.

The firmware (firmware/SEIRO_FLAG/intro.h) implements exactly this integer math;
run this script to regenerate the PROGMEM tables and the preview GIF:
    python intro_model.py            -> intro_preview.gif, intro_preview_sheet.png, prints C tables
"""
import math
from PIL import Image, ImageDraw, ImageFilter

# ---- hand-tuned 8x8 pixel version of the SEIRO "S" symbol (point-symmetric, like the vector logo)
LOGO = [  # option A: the "S" of the SEIRO wordmark (wide, geometric, slanted ends)
    "........",
    ".######+",
    "##......",
    "+######.",
    ".######+",
    "......##",
    "+######.",
    "........",
]
LEVEL = {".": 0, "#": 255, "+": 90}
logo = [[LEVEL[c] for c in row] for row in LOGO]

# ---- pen path (pixel-centre coordinates) the S is "written" along
PATH = [  # (x, y) ; None = pen lift (short jump). Writes the S like a hand would.
    (7.4, 1.0), (1.2, 1.0), (0.2, 2.2), (1.0, 3.5), (6.6, 3.5), (7.4, 5.0), (6.2, 6.0), (-0.2, 6.0),
]
JUMP_COST = 0.6  # px-equivalent "length" of the pen lift


def path_param():
    """reveal[y][x] in 1..250 along the path (0 = not part of the logo)."""
    segs, total, cur, prev = [], 0.0, 0.0, None
    for p in PATH:
        if p is None:
            prev = None
            cur += JUMP_COST
            continue
        if prev is not None:
            L = math.dist(prev, p)
            segs.append((prev, p, cur, L))
            cur += L
        prev = p
    total = cur
    rev = [[0] * 8 for _ in range(8)]
    for y in range(8):
        for x in range(8):
            if not logo[y][x]:
                continue
            best = (1e9, 0)
            for a, b, s0, L in segs:
                ax, ay = a; bx, by = b
                t = max(0, min(1, ((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / (L * L)))
                px, py = ax + t * (bx - ax), ay + t * (by - ay)
                d = math.dist((x, y), (px, py))
                if d < best[0]:
                    best = (d, s0 + t * L)
            rev[y][x] = 1 + int(round(best[1] / total * 249))
    return rev


REVEAL = path_param()

# ---- timeline (ms) -- keep in sync with intro.h
T_DRAW0, T_DRAW1 = 120, 1020      # pen writes the S
T_LOCK1 = 1300                    # lock flash settles
T_SHINE0, T_SHINE1 = 1650, 2250   # glass shine sweep
T_ERASE0, T_ERASE1 = 2700, 3350   # tail chases the S away
T_END = 3450
REST = 170                        # logo level while holding (the shine lifts it to 255)


def smooth(p):  # smoothstep 0..255 -> 0..255
    return p * p * (765 - 2 * p) // 65025


def clamp(v, lo=0, hi=255):
    return lo if v < lo else hi if v > hi else v


def render(t):
    """Return 64 (r,g,b) tuples for time t (ms). Mirrors intro.h integer math."""
    out = []
    head = smooth(clamp((t - T_DRAW0) * 255 // (T_DRAW1 - T_DRAW0))) if t >= T_DRAW0 else -1
    tail = smooth(clamp((t - T_ERASE0) * 255 // (T_ERASE1 - T_ERASE0))) if t >= T_ERASE0 else -1
    for y in range(8):
        for x in range(8):
            v, rv = logo[y][x], REVEAL[y][x]
            r = g = b = 0
            if v:
                # --- draw-on: lit once the pen passed; fresh pixels are cyan-hot and cool to white
                since = (head - rv) if head >= 0 else -1          # 0..255 "path units" since reveal
                if since >= 0:
                    cool = clamp(since * 4)                       # 0 fresh .. 255 settled
                    if t > T_DRAW1:                               # the last pixels settle by time
                        cool = max(cool, clamp((t - T_DRAW1) * 255 // 260))
                    lvl = 255
                    # lock flash then settle to REST
                    if t >= T_DRAW1:
                        k = clamp((t - T_DRAW1) * 255 // (T_LOCK1 - T_DRAW1))
                        lvl = 255 - (255 - REST) * smooth(k) // 255
                    # shine sweep (diagonal band) during hold
                    if T_SHINE0 <= t < T_SHINE1:
                        pos = (t - T_SHINE0) * 22 * 16 // (T_SHINE1 - T_SHINE0) - 5 * 16   # band centre, 1/16 px
                        d = abs((x + (7 - y)) * 16 - pos)
                        if d < 40:
                            lvl = clamp(lvl + (40 - d) * (255 - REST) // 40)
                    cr = 255 * cool // 255 + 40 * (255 - cool) // 255
                    cg = 255 * cool // 255 + 210 * (255 - cool) // 255
                    cb = 255
                    s = v * lvl // 255
                    r, g, b = cr * s // 255, cg * s // 255, cb * s // 255
                elif head >= 0 and rv - head < 22:                # glow just ahead of the pen
                    a = (22 - (rv - head)) * 7
                    r, g, b = 30 * a // 255, 170 * a // 255, 255 * a // 255
                # --- erase: tail eats the S; pixels flare red (tail-lights) and go dark
                if tail >= 0 and (r or g or b):
                    gone = tail - rv                              # >0: tail passed this pixel
                    if gone >= 0:
                        e = clamp(gone * 6)                       # 0 just reached .. 255 gone
                        if e < 255:
                            f = 255 - e
                            r, g, b = 255 * f // 255, 30 * f * f // 65025, 10 * f * f // 65025
                        else:
                            r = g = b = 0
                    elif gone > -14:                              # ember warning just before the tail
                        w = (14 + gone) * 18
                        r = clamp(r + w // 3); g = g * (255 - w) // 255; b = b * (255 - w) // 255
            # --- final fade of any remaining ember
            if t >= T_ERASE1:
                k = 255 - clamp((t - T_ERASE1) * 255 // (T_END - T_ERASE1))
                r, g, b = r * k // 255, g * k // 255, b * k // 255
            out.append((r, g, b))
    return out


# ---- preview: LED matrix look behind smoked glass
def frame_image(px, cell=48):
    W = 8 * cell + 2 * cell // 2
    img = Image.new("RGB", (W, W), (8, 8, 10))
    glow = Image.new("RGB", (W, W), (0, 0, 0))
    d, dg = ImageDraw.Draw(img), ImageDraw.Draw(glow)
    o = cell // 2
    for i, (r, g, b) in enumerate(px):
        x, y = i % 8, i // 8
        cx, cy = o + x * cell + cell // 2, o + y * cell + cell // 2
        rr = int(cell * 0.42)
        dg.ellipse([cx - rr * 1.6, cy - rr * 1.6, cx + rr * 1.6, cy + rr * 1.6], fill=(r // 2, g // 2, b // 2))
        base = (18, 18, 20)
        col = (max(base[0], r), max(base[1], g), max(base[2], b))
        d.ellipse([cx - rr, cy - rr, cx + rr, cy + rr], fill=col)
    glow = glow.filter(ImageFilter.GaussianBlur(cell * 0.45))
    return _add(img, glow)


def _add(a, b):
    from PIL import ImageChops
    return ImageChops.add(a, b)


if __name__ == "__main__":
    frames, step = [], 30
    for t in range(0, T_END + 400, step):
        frames.append(frame_image(render(t)))
    frames[0].save("intro_preview.gif", save_all=True, append_images=frames[1:], duration=step, loop=0, optimize=False)
    keys = [300, 600, 900, 1150, 1500, 1850, 1960, 2900, 3150, 3400]
    sheet = Image.new("RGB", (5 * 216, 2 * 240), (30, 30, 34))
    dd = ImageDraw.Draw(sheet)
    for k, t in enumerate(keys):
        im = frame_image(render(t), cell=24).resize((200, 200))
        sheet.paste(im, ((k % 5) * 216 + 8, (k // 5) * 240 + 8))
        dd.text(((k % 5) * 216 + 10, (k // 5) * 240 + 214), f"{t} ms", fill=(220, 220, 220))
    sheet.save("intro_preview_sheet.png")
    print("// generated by design/intro_model.py")
    print("static const uint8_t INTRO_LOGO[64] PROGMEM = {" + ",".join(str(v) for row in logo for v in row) + "};")
    print("static const uint8_t INTRO_REVEAL[64] PROGMEM = {" + ",".join(str(v) for row in REVEAL for v in row) + "};")
