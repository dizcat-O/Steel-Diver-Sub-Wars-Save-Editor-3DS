"""Render the draw-call recordings (tests/_shots/shot_*.txt, made by tests/build_shots.bat) to PNG screenshots.

The calls come from the app's real UI code (ui.c / views.c); only the pixel pushing is done here with Pillow, using the
placeholder art (no game assets) and a stand-in font, so these are faithful layouts rather than console captures.
Output: docs/screenshots/<scene>.png (top + bottom screen) and docs/screenshots/overview.png
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "gen"))
from gen_sprites import placeholder_sheets  # noqa: E402

S = 2                                         # supersampling / output scale
SHOTS = ROOT / "tests" / "_shots"
OUT = ROOT / "docs" / "screenshots"
OUT.mkdir(parents=True, exist_ok=True)

ICONS, BGS, PORT = placeholder_sheets()
SHEETS = [ICONS, BGS, PORT]


def font(px, bold=False):
    for name in ("segoeuib.ttf" if bold else "segoeui.ttf", "arial.ttf", "DejaVuSans.ttf"):
        for base in ("C:/Windows/Fonts/", ""):
            try:
                return ImageFont.truetype(base + name, max(6, int(round(px))))
            except OSError:
                pass
    return ImageFont.load_default()


def rgba(c):
    c = int(c)
    return (c & 255, (c >> 8) & 255, (c >> 16) & 255, (c >> 24) & 255)


class Screen:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.img = Image.new("RGB", (w * S, h * S), (20, 8, 42))
        self.d = ImageDraw.Draw(self.img, "RGBA")

    def rect(self, x, y, w, h, c):
        self.d.rectangle([x * S, y * S, (x + w) * S - 1, (y + h) * S - 1], fill=rgba(c))

    def grad(self, x, y, w, h, c0, c1):
        a, b = rgba(c0), rgba(c1)
        for row in range(int(h * S)):
            t = row / max(1, h * S - 1)
            col = tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(4))
            yy = y * S + row
            self.d.rectangle([x * S, yy, (x + w) * S - 1, yy], fill=col)

    def rrect(self, x, y, w, h, r, c):
        r = min(r, int(h / 2), int(w / 2))
        self.d.rounded_rectangle([x * S, y * S, (x + w) * S - 1, (y + h) * S - 1], radius=r * S, fill=rgba(c))

    def rout(self, x, y, w, h, r, c):
        r = min(r, int(h / 2), int(w / 2))
        self.d.rounded_rectangle([x * S, y * S, (x + w) * S - 1, (y + h) * S - 1], radius=r * S, outline=rgba(c), width=S)

    def circle(self, x, y, r, c):
        self.d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=rgba(c))

    def line(self, x0, y0, x1, y1, th, c):
        self.d.line([x0 * S, y0 * S, x1 * S, y1 * S], fill=rgba(c), width=max(1, int(th * S)))

    def tri(self, pts, c):
        self.d.polygon([(pts[i] * S, pts[i + 1] * S) for i in (0, 2, 4)], fill=rgba(c))

    def text(self, x, y, scale, c, align, s, maxw=None):
        size = 26 * scale * S
        yy = y
        if maxw is not None:
            w = font(size).getlength(s)
            if w > maxw * S and w > 0:
                sx = scale * maxw * S / w
                sx = max(sx, scale * 0.55)
                size = 26 * sx * S if sx > scale * 0.55 else 26 * scale * 0.55 * S
                yy = y + (scale - size / (26 * S)) * 8.0
        anchor = {0: "la", 1: "ma", 2: "ra"}[align]
        self.d.text((x * S, yy * S), s, fill=rgba(c), font=font(size), anchor=anchor)

    def image(self, sheet, idx, x, y, w, h, alpha, dim):
        try:
            src = SHEETS[sheet][idx].convert("RGBA")
        except IndexError:
            return
        im = src.resize((max(1, round(w * S)), max(1, round(h * S))), Image.BICUBIC)
        px = im.load()
        for yy in range(im.height):
            for xx in range(im.width):
                r, g, b, a = px[xx, yy]
                if dim:
                    r, g, b = (round(r * 0.38 + 5 * 0.62), round(g * 0.38 + 24 * 0.62), round(b * 0.38 + 38 * 0.62))
                px[xx, yy] = (r, g, b, round(a * alpha))
        self.img.paste(im.convert("RGB"), (round(x * S), round(y * S)), im.getchannel("A"))
        self.d = ImageDraw.Draw(self.img, "RGBA")

    def background(self, w, p, t):
        if w >= 400:
            ox = -10.0 + 10.0 * math.sin(t * 0.12)
            self.image(1, 1, ox, 0, 420, 240, 1.0, False)
            self.grad(0, 0, w, 240, 20 | 3 << 8 | 30 << 16 | 150 << 24, 13 | 2 << 8 | 18 << 16 | 225 << 24)
        else:
            self.image(1, 0, 0, 0, 320, 240, 1.0, False)
            self.grad(0, 0, w, 240, 28 | 4 << 8 | 44 << 16 | 170 << 24, 16 | 2 << 8 | 22 << 16 | 225 << 24)
        for i in range(3):                    # light shafts
            cx = w * (0.2 + 0.3 * i) + math.sin(t * 0.25 + i * 2.1) * 26 - p * 0.2
            wd = 36 + 10 * math.sin(t * 0.4 + i)
            self.d.polygon([((cx - wd * 0.2) * S, 0), ((cx + wd * 0.2) * S, 0), ((cx + wd * 1.4) * S, 240 * S)], fill=(164, 120, 240, 14))
        rng = random.Random(7 + w)
        for _ in range(24):                   # bubbles
            bx, by, br = rng.random() * w, rng.random() * 240, 1.5 + rng.random() * 4.5
            self.circle(bx, by, br, 218 | 170 << 8 | 245 << 16 | 38 << 24)
            self.circle(bx - br * 0.3, by - br * 0.3, br * 0.35, 255 | 255 << 8 | 255 << 16 | 70 << 24)
        for x in range(0, w, 16):             # surface wave
            y0 = 5 + math.sin(t * 1.6 + x * 0.045) * 2
            y1 = 5 + math.sin(t * 1.6 + (x + 16) * 0.045) * 2
            self.line(x, y0, x + 16, y1, 1.5, 208 | 150 << 8 | 245 << 16 | 70 << 24)


def render(path):
    screens = {"top": Screen(400, 240), "bottom": Screen(320, 240)}
    cur = None
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        f = line.split("\t")
        op = f[0]
        if op == "SCREEN":
            cur = screens[f[1]]
            continue
        n = [float(v) for v in f[1:]] if op in ("RECT", "GRAD", "RRECT", "ROUT", "CIRCLE", "LINE", "TRI", "SHADOW", "BG", "IMG") else None
        if op == "RECT":
            cur.rect(*n[:4], n[4])
        elif op == "GRAD":
            cur.grad(*n[:4], n[4], n[5])
        elif op == "RRECT":
            cur.rrect(n[0], n[1], n[2], n[3], int(n[4]), n[5])
        elif op == "ROUT":
            cur.rout(n[0], n[1], n[2], n[3], int(n[4]), n[5])
        elif op == "CIRCLE":
            cur.circle(*n)
        elif op == "LINE":
            cur.line(*n)
        elif op == "TRI":
            cur.tri(n[:6], n[6])
        elif op == "SHADOW":
            x, y, w, h, r, sp = n
            for i in (3, 2, 1):
                s = sp * i / 3
                cur.rrect(x - s, y - s + 2, w + 2 * s, h + 2 * s, int(r + s), 22 << 24)
        elif op == "BG":
            cur.background(int(n[0]), n[2], n[3])
        elif op == "IMG":
            cur.image(int(n[0]), int(n[1]), n[2], n[3], n[4], n[5], n[6], bool(n[7]))
        elif op == "TEXT":
            cur.text(float(f[1]), float(f[2]), float(f[3]), int(f[4]), int(f[5]), f[6])
        elif op == "FIT":
            cur.text(float(f[1]), float(f[2]), float(f[4]), int(f[5]), int(f[6]), f[7], maxw=float(f[3]))
    return screens


def compose(screens):
    tw, th = 400 * S, 240 * S
    bw = 320 * S
    pad = 18 * S
    W, H = tw + 2 * pad, 2 * th + 3 * pad
    bg = Image.new("RGB", (W, H), (14, 6, 30))
    d = ImageDraw.Draw(bg)
    for y in range(H):
        t = y / H
        d.line([0, y, W, y], fill=(int(24 - 10 * t), int(10 - 4 * t), int(52 - 22 * t)))
    for img, x, y in ((screens["top"].img, pad, pad), (screens["bottom"].img, pad + (tw - bw) // 2, 2 * pad + th)):
        d.rounded_rectangle([x - 4 * S, y - 4 * S, x + img.width + 4 * S, y + img.height + 4 * S], radius=6 * S, fill=(60, 40, 100))
        bg.paste(img, (x, y))
    return bg


def main():
    names = ["home", "subs", "sub", "crew", "profile", "numpad", "raw", "tools"]
    done = {}
    for n in names:
        p = SHOTS / f"shot_{n}.txt"
        if not p.exists():
            print("missing", p)
            continue
        im = compose(render(p))
        im.save(OUT / f"{n}.png", optimize=True)
        done[n] = im
        print("rendered", n, im.size)
    # overview: 2 x 2 of the most telling scenes, bottom screens only keeps the file small
    pick = [k for k in ("home", "subs", "crew", "numpad") if k in done]
    if pick:
        w, h = done[pick[0]].size
        sc = 0.5
        tile = (int(w * sc), int(h * sc))
        ov = Image.new("RGB", (tile[0] * 2, tile[1] * 2), (14, 6, 30))
        for i, k in enumerate(pick):
            ov.paste(done[k].resize(tile, Image.LANCZOS), ((i % 2) * tile[0], (i // 2) * tile[1]))
        ov.save(OUT / "overview.png", optimize=True)
        print("overview", ov.size)


if __name__ == "__main__":
    main()
