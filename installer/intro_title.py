#!/usr/bin/env python3
"""Draws the launcher's intro title (only our own text and sparks, transparent) into src/assets/intro/title-{de,en}.webm.
Needs Pillow, numpy and ffmpeg with libvpx."""
import math, subprocess
import numpy as np
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
root = Path(__file__).resolve().parent.parent
W, H, S = 1920, 1080, 1.5
font = lambda name, size: ImageFont.truetype(str(root / "src/assets/fonts" / name), int(size * S))
russo = lambda s: font("RussoOne-Regular.ttf", s)
barlow = lambda s: font("Barlow-SemiBold.ttf", s)
ease = lambda x: 1 - (1 - min(1, max(0, x))) ** 3

def text(img, s, f, cy, alpha=1, fill=(255, 255, 255), track=0, scale=1):
    layer = Image.new("RGBA", (W, H), (0, 0, 0, 0)); d = ImageDraw.Draw(layer)
    cy *= S; track *= S
    x = (W - sum(d.textlength(c, font=f) + track for c in s) + track) / 2
    for c in s:
        d.text((x, cy), c, font=f, fill=fill + (int(255 * max(0, min(1, alpha))),), anchor="lm")
        x += d.textlength(c, font=f) + track
    if scale != 1:
        b = layer.resize((int(W * scale), int(H * scale)), Image.BICUBIC)
        layer = Image.new("RGBA", (W, H), (0, 0, 0, 0)); layer.paste(b, (int(W / 2 - W * scale / 2), int(cy - cy * scale)))
    img.alpha_composite(layer)

def frames(title, sub, presents):
    embers = np.random.default_rng(1).random((90, 4))
    for i in range(250):
        t = i / 25
        img = Image.new("RGBA", (W, H), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
        for ex, ey, sp, r in embers:
            px = (ex * W + 45 * math.sin(t + ey * 9)) % W; py = (ey * H - t * (38 + 105 * sp)) % H
            d.ellipse([px, py, px + 2 + 4 * r, py + 2 + 4 * r], fill=(255, 150 + int(60 * sp), 60, 255))
        if t < 3:
            a = ease(t / 0.8) * (1 - ease((t - 2.5) / 0.5))
            text(img, "RATCHCORE", russo(64), 340, a, track=18 + int(10 * t / 3))
            text(img, presents, barlow(26), 405, a, (232, 170, 60), 12)
        else:
            u = ease((t - 3) / 0.45)
            text(img, title, russo(112), 340, u, track=4, scale=1 + 0.6 * (1 - u) + 0.008 * (t - 3))
            w = int(570 * ease((t - 3.4) / 0.6))
            if w: ImageDraw.Draw(img).rectangle([W / 2 - w, 630, W / 2 + w, 637], fill=(232, 170, 60, 255))
            text(img, sub, barlow(30), 465, ease((t - 4.2) / 0.7), (230, 225, 210), 8)
        flash = max(0, 1 - abs(t - 3.05) / 0.12)
        if flash: img.alpha_composite(Image.new("RGBA", (W, H), (255, 245, 220, int(153 * flash))))
        yield img

for code, words in {"de": ("FRONTSCHWEINE", "DER KRIEG UM DEN SCHWEINEFRASS", "PRÄSENTIERT"),
                    "en": ("HOGS OF WAR", "THE WAR FOR THE SWILL", "PRESENTS")}.items():
    out = root / f"src/assets/intro/title-{code}.webm"
    p = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgba", "-s", f"{W}x{H}", "-r", "25", "-i", "-",
                          "-c:v", "libvpx-vp9", "-pix_fmt", "yuva420p", "-b:v", "0", "-crf", "30", "-auto-alt-ref", "0", str(out)], stdin=subprocess.PIPE)
    for f in frames(*words): p.stdin.write(f.tobytes())
    p.stdin.close(); assert p.wait() == 0
    print(out, out.stat().st_size)
