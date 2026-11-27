"""Generate assets/icon.png (48x48), assets/banner.png (256x128) and assets/audio.wav (sonar ping).

  python gen/gen_assets.py                    original artwork (a drawn purple submarine) - fine for a public clone
  python gen/gen_assets.py --logo <logo.png>  use the game's Sub Wars logo (recolored purple) like the released build
"""
import argparse
import math
import random
import struct
import sys
import wave
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
from art_common import gradient, hue_to_purple  # noqa: E402

OUT = Path(__file__).resolve().parents[1] / "assets"
OUT.mkdir(exist_ok=True)

BG_TOP, BG_BOT = (74, 36, 140), (22, 8, 46)
LIGHT, ACCENT = (244, 238, 255), (190, 130, 255)


def font(size, bold=False):
    for name in ("arialbd.ttf" if bold else "arial.ttf", "DejaVuSans.ttf"):
        for base in ("C:/Windows/Fonts/", ""):
            try:
                return ImageFont.truetype(base + name, size)
            except OSError:
                pass
    return ImageFont.load_default()


def bubbles(d, w, h, n, seed):
    r = random.Random(seed)
    for _ in range(n):
        x, y, rad = r.random() * w, r.random() * h, 1 + r.random() * 4
        d.ellipse([x - rad, y - rad, x + rad, y + rad], outline=(210, 180, 255), width=1)


def draw_sub(d, cx, cy, s):
    hull, hull2 = (182, 116, 255), (120, 66, 200)
    d.rounded_rectangle([cx - 60 * s, cy - 14 * s, cx + 60 * s, cy + 26 * s], radius=20 * s, fill=hull2)
    d.rounded_rectangle([cx - 60 * s, cy - 14 * s, cx + 60 * s, cy + 20 * s], radius=17 * s, fill=hull)
    d.rounded_rectangle([cx - 16 * s, cy - 36 * s, cx + 22 * s, cy - 8 * s], radius=8 * s, fill=hull)
    d.rectangle([cx + 10 * s, cy - 52 * s, cx + 14 * s, cy - 30 * s], fill=hull2)
    d.rectangle([cx + 10 * s, cy - 52 * s, cx + 26 * s, cy - 48 * s], fill=hull2)
    d.polygon([(cx - 60 * s, cy + 6 * s), (cx - 82 * s, cy - 12 * s), (cx - 82 * s, cy + 26 * s)], fill=hull2)
    for k in range(4):
        x = cx - 30 * s + k * 22 * s
        d.ellipse([x - 5.5 * s, cy + 4 * s - 5.5 * s, x + 5.5 * s, cy + 4 * s + 5.5 * s], fill=(20, 8, 42))
        d.ellipse([x - 3.8 * s, cy + 4 * s - 3.8 * s, x + 3.8 * s, cy + 4 * s + 3.8 * s], fill=(226, 200, 255))


def fit(logo, w):
    return logo.resize((w, round(logo.height * w / logo.width)), Image.LANCZOS)


def make_images(logo_path):
    logo = hue_to_purple(Image.open(logo_path)) if logo_path else None

    # the logo has black lettering: give it a light lavender plate so it stays readable at 48 px
    icon = (gradient(48, 48, (226, 206, 255), (140, 90, 220)) if logo else gradient(48, 48, BG_TOP, BG_BOT)).convert("RGBA")
    d = ImageDraw.Draw(icon)
    if not logo:
        bubbles(d, 48, 48, 6, 3)
    if logo:
        l = fit(logo, 44)
        icon.alpha_composite(l, (2, (48 - l.height) // 2))
    else:
        draw_sub(d, 28, 28, 0.28)
    d.rectangle([0, 0, 47, 47], outline=(90, 50, 160))
    icon.convert("RGB").save(OUT / "icon.png")

    banner = gradient(256, 128, BG_TOP, BG_BOT).convert("RGBA")
    d = ImageDraw.Draw(banner)
    bubbles(d, 256, 128, 22, 7)
    if logo:
        l = fit(logo, 214)
        banner.alpha_composite(l, ((256 - l.width) // 2, 8))
        d.text((128, 104), "DIZCAT'S SDSW SAVE EDITOR", font=font(15, True), fill=LIGHT, anchor="mm")
        d.text((128, 120), "save editor for Steel Diver: Sub Wars", font=font(9), fill=ACCENT, anchor="mm")
    else:
        draw_sub(d, 168, 70, 0.62)
        d.text((14, 22), "DIZCAT'S", font=font(20, True), fill=LIGHT)
        d.text((14, 46), "SDSW Save Editor", font=font(14), fill=ACCENT)
    banner.convert("RGB").save(OUT / "banner.png")


def make_audio():
    rate, secs = 22050, 2.4
    frames = bytearray()
    for i in range(int(rate * secs)):
        t = i / rate
        v = math.sin(2 * math.pi * 1175 * t) * math.exp(-3.2 * t) * 0.55
        echo = 0.0
        if t > 0.55:
            echo = 0.5 * math.exp(-3.2 * (t - 0.55)) * math.sin(2 * math.pi * 1175 * (t - 0.55))
        fade = min(1.0, (secs - t) / 0.3)
        frames += struct.pack("<h", int(max(-1, min(1, (v + echo * 0.4) * fade)) * 20000))
    with wave.open(str(OUT / "audio.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(bytes(frames))


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--logo", type=Path, help="the game's logo.png (mode_title_u/logo.png)")
    a = ap.parse_args()
    make_images(a.logo)
    make_audio()
    print("assets written to", OUT)
