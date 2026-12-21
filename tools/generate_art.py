"""Generate the original crimson figure artwork embedded in Redshift Grid.

The image is fully procedural (numpy noise + PIL primitives): a rim-lit
environment-suit figure and a distant companion in a red fog field.
No source imagery is used, so the output is original and redistributable.
"""

from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "resources" / "art.jpg"
W, H = 1200, 2144
rng = np.random.default_rng(20261221)


def fbm(width, height, octaves=6, base=4, seed_rng=None):
    """Fractal value noise in [0,1] built from upscaled random grids."""
    r = seed_rng or rng
    acc = np.zeros((height, width), dtype=np.float64)
    amp_total = 0.0
    for o in range(octaves):
        cells = base * (2 ** o)
        grid = r.random((cells + 1, cells + 1))
        ys = np.linspace(0, cells, height)
        xs = np.linspace(0, cells, width)
        xi = np.clip(xs.astype(int), 0, cells - 1)
        yi = np.clip(ys.astype(int), 0, cells - 1)
        xf = (xs - xi)[None, :]
        yf = (ys - yi)[:, None]
        g00 = grid[yi[:, None], xi[None, :]]
        g10 = grid[yi[:, None], xi[None, :] + 1]
        g01 = grid[yi[:, None] + 1, xi[None, :]]
        g11 = grid[yi[:, None] + 1, xi[None, :] + 1]
        top = g00 * (1 - xf) + g10 * xf
        bot = g01 * (1 - xf) + g11 * xf
        layer = top * (1 - yf) + bot * yf
        amp = 0.5 ** o
        acc += layer * amp
        amp_total += amp
    acc /= amp_total
    acc -= acc.min()
    span = acc.max() or 1.0
    return acc / span


def radial(width, height, cx, cy, radius, power=2.0):
    ys, xs = np.mgrid[0:height, 0:width].astype(np.float64)
    d = np.sqrt((xs - cx) ** 2 + (ys - cy) ** 2) / radius
    return np.clip(1.0 - d, 0.0, 1.0) ** power


def hexrgb(value):
    return tuple(int(value[i:i + 2], 16) for i in (1, 3, 5))


def build_figure_masks():
    """Two stylized environment-suit figures, geometric and original.

    Returns (near_mask, far_mask) so the distant figure can be veiled
    by fog separately from the near one.
    """
    near = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(near)

    # Primary figure, right of center, cropped by the bottom edge.
    cx = W * 0.68
    helmet_cy = H * 0.40
    helmet_r = W * 0.135

    # torso: broad trapezoid falling off the bottom of frame
    torso_top = helmet_cy + helmet_r * 0.75
    d.polygon([
        (cx - W * 0.17, torso_top),
        (cx + W * 0.17, torso_top),
        (cx + W * 0.30, H * 1.02),
        (cx - W * 0.30, H * 1.02),
    ], fill=255)

    # shoulders: rounded mass
    d.ellipse([cx - W * 0.23, torso_top - H * 0.02,
               cx + W * 0.23, torso_top + H * 0.10], fill=255)

    # backpack / life-support block on the figure's left
    d.rounded_rectangle([cx - W * 0.31, torso_top + H * 0.01,
                         cx - W * 0.17, torso_top + H * 0.30],
                        radius=W * 0.02, fill=255)

    # helmet: circle with a slightly flattened bottom
    d.ellipse([cx - helmet_r, helmet_cy - helmet_r,
               cx + helmet_r, helmet_cy + helmet_r], fill=255)
    d.rectangle([cx - helmet_r * 0.8, helmet_cy,
                 cx + helmet_r * 0.8, helmet_cy + helmet_r * 0.9], fill=255)

    # neck ring
    d.rounded_rectangle([cx - helmet_r * 0.62, helmet_cy + helmet_r * 0.72,
                         cx + helmet_r * 0.62, helmet_cy + helmet_r * 1.05],
                        radius=W * 0.015, fill=255)

    # second, smaller figure in the distance on the left
    far = Image.new("L", (W, H), 0)
    d2 = ImageDraw.Draw(far)
    cx2 = W * 0.15
    helmet_cy2 = H * 0.52
    helmet_r2 = W * 0.042
    torso_top2 = helmet_cy2 + helmet_r2 * 0.8
    d2.polygon([
        (cx2 - W * 0.055, torso_top2),
        (cx2 + W * 0.055, torso_top2),
        (cx2 + W * 0.10, H * 1.02),
        (cx2 - W * 0.10, H * 1.02),
    ], fill=255)
    d2.ellipse([cx2 - W * 0.075, torso_top2 - H * 0.012,
                cx2 + W * 0.075, torso_top2 + H * 0.055], fill=255)
    d2.ellipse([cx2 - helmet_r2, helmet_cy2 - helmet_r2,
                cx2 + helmet_r2, helmet_cy2 + helmet_r2], fill=255)
    d2.rectangle([cx2 - helmet_r2 * 0.8, helmet_cy2,
                  cx2 + helmet_r2 * 0.8, helmet_cy2 + helmet_r2 * 0.9], fill=255)

    return near, far


def main():
    # ---- atmospheric fog field -------------------------------------------
    clouds = fbm(W, H, octaves=6, base=3)
    detail = fbm(W, H, octaves=5, base=10)
    fog = np.clip(clouds * 0.75 + detail * 0.35 - 0.18, 0, 1)

    ys, xs = np.mgrid[0:H, 0:W].astype(np.float64)
    gx = xs / W
    gy = ys / H

    # bright mass upper-right, darkness lower-left
    gradient = np.clip(0.62 * gx + 0.38 * (1 - gy), 0, 1) ** 1.4
    floor_glow = np.clip(1 - np.abs(gy - 0.88) * 2.4, 0, 1) * np.clip(gx - 0.15, 0, 1)

    # focal lamp glow in the upper right, separated from the helmet
    lamp = radial(W, H, W * 0.88, H * 0.28, W * 0.24, power=2.4)
    lamp_core = radial(W, H, W * 0.88, H * 0.28, W * 0.075, power=1.4)

    foglit = fog * (0.30 + 0.85 * gradient) + floor_glow * 0.30

    crimson = np.zeros((H, W, 3), dtype=np.float64)
    crimson[..., 0] = foglit * (0.95 + 0.9 * lamp) + lamp * 0.55 + lamp_core * 1.3
    crimson[..., 1] = foglit * 0.045 + lamp * 0.05 + lamp_core * 0.30
    crimson[..., 2] = foglit * (0.11 + 0.16 * lamp) + lamp * 0.13 + lamp_core * 0.55

    # deep red vignette wash so nothing is pure black in the lit zones
    crimson[..., 0] += 0.012 * gradient
    crimson[..., 2] += 0.004 * gradient

    # ---- figures ----------------------------------------------------------
    near_mask, far_mask = build_figure_masks()
    combined = Image.new("L", (W, H), 0)
    combined.paste(255, (0, 0), near_mask)
    combined.paste(255, (0, 0), far_mask)
    near_np = np.asarray(near_mask, dtype=np.float64) / 255.0
    far_np = np.asarray(far_mask, dtype=np.float64) / 255.0

    rim = combined.filter(ImageFilter.GaussianBlur(6))
    inner = combined.filter(ImageFilter.GaussianBlur(22))
    rim_np = np.clip((np.asarray(rim, dtype=np.float64) - np.asarray(inner, dtype=np.float64)) / 255.0, 0, 1)

    # rim light strongest on the right side of the silhouettes
    side = np.clip(gx * 1.15, 0, 1)
    rim_strength = rim_np * (0.45 + 1.05 * side) * (0.55 + 0.45 * fog)

    rim_col = np.zeros_like(crimson)
    rim_col[..., 0] = rim_strength * 1.55
    rim_col[..., 1] = rim_strength * 0.08
    rim_col[..., 2] = rim_strength * 0.34

    scene = crimson + rim_col

    # the near figure is nearly black; the distant one is veiled by fog
    figure_dim = (1.0 - near_np * 0.90) * (1.0 - far_np * 0.42)
    scene *= figure_dim[..., None]

    # visor slits: thin horizontal glow strips inside each helmet
    visor_layer = Image.new("L", (W, H), 0)
    vd = ImageDraw.Draw(visor_layer)
    vx, vy = W * 0.68, H * 0.405
    vd.rounded_rectangle([vx - W * 0.075, vy - H * 0.007, vx + W * 0.045, vy + H * 0.007],
                         radius=H * 0.006, fill=255)
    vx2, vy2 = W * 0.15, H * 0.522
    vd.rounded_rectangle([vx2 - W * 0.024, vy2 - H * 0.003, vx2 + W * 0.015, vy2 + H * 0.003],
                         radius=H * 0.002, fill=170)
    visor_blur = visor_layer.filter(ImageFilter.GaussianBlur(3))
    visor_np = np.asarray(visor_blur, dtype=np.float64) / 255.0
    visor_glow = visor_layer.filter(ImageFilter.GaussianBlur(14))
    visor_glow_np = np.asarray(visor_glow, dtype=np.float64) / 255.0

    scene[..., 0] += visor_np * 0.55 + visor_glow_np * 0.28
    scene[..., 1] += visor_np * 0.06 + visor_glow_np * 0.02
    scene[..., 2] += visor_np * 0.30 + visor_glow_np * 0.14

    # lamp bloom back over silhouettes
    bloom = radial(W, H, W * 0.88, H * 0.28, W * 0.42, power=2.8)
    scene[..., 0] += bloom * 0.30
    scene[..., 2] += bloom * 0.10

    # ---- grade -------------------------------------------------------------
    # mild film grain baked into the art (the shader adds more at runtime)
    grain = rng.normal(0.0, 0.012, (H, W, 1))
    scene += grain

    # gentle contrast curve
    scene = np.clip(scene, 0, 1) ** 1.06

    img = Image.fromarray((np.clip(scene, 0, 1) * 255).astype(np.uint8), "RGB")
    img = img.filter(ImageFilter.GaussianBlur(0.4))
    img.save(OUT, quality=90)
    print("wrote", OUT, img.size, OUT.stat().st_size)


if __name__ == "__main__":
    main()
