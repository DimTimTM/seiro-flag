"""Device picture for SimHub (512x512 PNG, transparent background): SEIRO FLAG front view.

    python device_picture.py  ->  seiro-flag.png
Style follows the website concept renders (black body, smoked glass, SEIRO under the matrix).
"""
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageChops
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import intro_model as im

SS = 4                      # supersampling
W = 512 * SS


def rr(d, box, r, **kw):
    d.rounded_rectangle([int(v) for v in box], radius=int(r), **kw)


def main():
    img = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    S = SS
    body = (36 * S, 36 * S, 476 * S, 476 * S)
    # soft drop shadow
    sh = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle([40 * S, 52 * S, 472 * S, 484 * S], radius=70 * S, fill=(0, 0, 0, 150))
    img.alpha_composite(sh.filter(ImageFilter.GaussianBlur(10 * S)))
    # body with a subtle bevel
    rr(d, body, 72 * S, fill=(22, 23, 26, 255))
    rr(d, (40 * S, 40 * S, 472 * S, 472 * S), 68 * S, fill=(30, 31, 35, 255))
    # smoked glass front
    glass = (66 * S, 66 * S, 446 * S, 446 * S)
    rr(d, glass, 46 * S, fill=(9, 10, 12, 255))
    # LEDs: unlit grid + the "S" from the intro (settled white)
    px = im.render(1900)
    grid0, step = 104 * S, 38 * S
    glow = Image.new("RGB", (W, W), (0, 0, 0))
    dg = ImageDraw.Draw(glow)
    for i, (r, g, b) in enumerate(px):
        x, y = i % 8, i // 8
        cx, cy = grid0 + x * step + step // 2, 78 * S + y * step + step // 2
        h = 15 * S
        lit = r + g + b > 30
        col = (max(r, 26), max(g, 27), max(b, 30)) if lit else (24, 25, 28)
        rr(d, (cx - h, cy - h, cx + h, cy + h), 5 * S, fill=col + (255,))
        if lit:
            dg.rounded_rectangle([cx - h * 1.5, cy - h * 1.5, cx + h * 1.5, cy + h * 1.5], radius=8 * S,
                                 fill=(r * 2 // 3, g * 2 // 3, b * 2 // 3))
    glow = glow.filter(ImageFilter.GaussianBlur(14 * S))
    rgb = ImageChops.add(img.convert("RGB"), glow)
    img = Image.merge("RGBA", (*rgb.split(), img.split()[3]))
    d = ImageDraw.Draw(img)
    # wordmark under the matrix
    try:
        font = ImageFont.truetype("bahnschrift.ttf", 30 * S)
    except OSError:
        font = ImageFont.truetype("arial.ttf", 28 * S)
    text = "S E I R O"
    tw = d.textlength(text, font=font)
    d.text(((W - tw) / 2, 398 * S), text, font=font, fill=(205, 207, 212, 255))
    # glass reflection
    refl = Image.new("L", (W, W), 0)
    ImageDraw.Draw(refl).polygon([(66 * S, 66 * S), (300 * S, 66 * S), (66 * S, 300 * S)], fill=22)
    mask = Image.new("L", (W, W), 0)
    ImageDraw.Draw(mask).rounded_rectangle([int(v) for v in glass], radius=46 * S, fill=255)
    refl = ImageChops.multiply(refl.filter(ImageFilter.GaussianBlur(30 * S)), mask)
    white = Image.new("RGBA", (W, W), (255, 255, 255, 0))
    white.putalpha(refl)
    img.alpha_composite(white)
    img = img.resize((512, 512), Image.LANCZOS)
    img.save("seiro-flag.png")
    print("seiro-flag.png", img.size)


if __name__ == "__main__":
    main()
