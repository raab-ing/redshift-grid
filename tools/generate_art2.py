"""Procedurally generated original artwork for Redshift Grid: astronauts in crimson fog.

Fully original — heightfield-rendered figures with pseudo-3D shading, layered
fog banks, emissive details and an illustrated grade. No source imagery.
"""

from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

from figure_render import FigureBuilder, smoothstep

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "resources" / "art.jpg"
W, H = 1920, 1440
rng = np.random.default_rng(20261221)


def fbm(width, height, octaves=5, base=4, seed=1):
    r = np.random.default_rng(seed)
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
        xw = xf * xf * (3 - 2 * xf)
        yw = yf * yf * (3 - 2 * yf)
        g00 = grid[yi[:, None], xi[None, :]]
        g10 = grid[yi[:, None], xi[None, :] + 1]
        g01 = grid[yi[:, None] + 1, xi[None, :]]
        g11 = grid[yi[:, None] + 1, xi[None, :] + 1]
        top = g00 * (1 - xw) + g10 * xw
        bot = g01 * (1 - xw) + g11 * xw
        acc += (top * (1 - yw) + bot * yw) * (0.5 ** o)
        amp_total += 0.5 ** o
    acc /= amp_total
    acc -= acc.min()
    return acc / max(acc.max(), 1e-9)


def blur(arr, radius):
    im = Image.fromarray((np.clip(arr, 0, 1) * 255).astype(np.uint8))
    im = im.filter(ImageFilter.GaussianBlur(radius))
    return np.asarray(im).astype(np.float64) / 255.0


ys_grid, xs_grid = np.mgrid[0:H, 0:W].astype(np.float64)

# light: from upper right, slightly frontal
LX, LY, LZ = 0.55, -0.62, 0.56
_ln = np.sqrt(LX * LX + LY * LY + LZ * LZ)
LX, LY, LZ = LX / _ln, LY / _ln, LZ / _ln

glow_x, glow_y = W * 0.85, H * 0.14

# ------------------------------------------------------------------ canvas --
vgrad = ys_grid / H
img = np.zeros((H, W, 3), dtype=np.float64)

# sky: near-black crimson, brighter upper right
dg = np.sqrt(((xs_grid - glow_x) / (W * 0.52)) ** 2 + ((ys_grid - glow_y) / (H * 0.60)) ** 2)
glow = np.clip(1.0 - dg, 0.0, 1.0) ** 2.0
dg2 = np.sqrt(((xs_grid - glow_x) / (W * 0.22)) ** 2 + ((ys_grid - glow_y) / (H * 0.28)) ** 2)
glow_core = np.clip(1.0 - dg2, 0.0, 1.0) ** 1.6

# glow noise modulation so it isn't a clean disc
gnoise = fbm(W, H, octaves=5, base=5, seed=41)
glow *= 0.75 + 0.5 * gnoise
glow_core *= 0.85 + 0.3 * gnoise

img[:, :, 0] = 0.045 + glow * 0.55 + glow_core * 0.75
img[:, :, 1] = 0.003 + glow * 0.035 + glow_core * 0.10
img[:, :, 2] = 0.010 + glow * 0.09 + glow_core * 0.20

# far fog behind everything
fog_far = fbm(W // 2, H // 2, octaves=5, base=3, seed=11)
fog_far = np.asarray(Image.fromarray((fog_far * 255).astype(np.uint8)).resize((W, H), Image.BILINEAR)).astype(np.float64) / 255.0
fog_far = blur(fog_far, 6)
floor_fog = smoothstep(0.30, 0.95, vgrad) * 0.9 + 0.20
fog_far_dense = np.clip(fog_far * (0.50 + 0.9 * floor_fog) + floor_fog * 0.30 - 0.22, 0, 1)

toward_glow = np.clip(1.0 - dg * 1.15, 0, 1) ** 2
fog_r = 0.30 + 0.60 * toward_glow
fog_g = 0.018 + 0.055 * toward_glow
fog_b = 0.070 + 0.15 * toward_glow

fs = fog_far_dense * 0.72
img[:, :, 0] = img[:, :, 0] * (1 - fs) + fog_r * fs
img[:, :, 1] = img[:, :, 1] * (1 - fs) + fog_g * fs
img[:, :, 2] = img[:, :, 2] * (1 - fs) + fog_b * fs


# ------------------------------------------------------------------ figure --
def draw_figure(cx, cy, R, depth, lean=0.0, pose=0.0):
    """Astronaut walking toward viewer. cx,cy = helmet center, R = helmet radius.
    depth in 0..1 controls fog veiling. Returns nothing; composites into img."""

    fb = FigureBuilder(W, H)
    cl = np.cos(lean)
    sl = np.sin(lean)

    def tf(dx, dy):
        # lean transform around helmet center
        return cx + dx * cl - dy * sl, cy + dx * sl + dy * cl

    # backpack first (behind) — visible humps beside torso
    bx, by = tf(-0.02 * R, 1.55 * R)
    fb.box(bx, by, 0.72 * R, 0.78 * R, depth=1.6 * R)
    # torso: chest + belly merged capsules
    x0, y0 = tf(0, 1.0 * R)
    x1, y1 = tf(0, 2.4 * R)
    fb.capsule(x0, y0, x1, y1, 1.15 * R, depth=2.0 * R)
    x2, y2 = tf(0, 2.3 * R)
    x3, y3 = tf(0.02 * R, 3.3 * R)
    fb.capsule(x2, y2, x3, y3, 0.88 * R, depth=1.8 * R)
    # hips/pelvis
    x4, y4 = tf(0, 3.6 * R)
    fb.sphere(x4, y4, 0.68 * R, 0.45 * R, depth=1.7 * R)

    # legs: walking pose — one forward (toward viewer-right), one back
    sw = 0.16 * np.sin(pose)
    lx1, ly1 = tf((-0.34 - sw) * R, 3.9 * R)
    lx2, ly2 = tf((-0.42 - sw) * R, 5.7 * R)
    fb.capsule(lx1, ly1, lx2, ly2, 0.33 * R, depth=1.5 * R)
    rx1, ry1 = tf((0.34 + sw) * R, 3.9 * R)
    rx2, ry2 = tf((0.44 + sw) * R, 5.8 * R)
    fb.capsule(rx1, ry1, rx2, ry2, 0.33 * R, depth=1.5 * R)

    # arms: hang down, slight outward bow, alternating swing
    asw = 0.12 * np.sin(pose)
    ax1, ay1 = tf((-0.98 + asw) * R, 1.25 * R)
    ax2, ay2 = tf((-1.02 + asw) * R, 3.0 * R)
    fb.capsule(ax1, ay1, ax2, ay2, 0.28 * R, depth=1.5 * R)
    bx1, by1 = tf((0.98 - asw) * R, 1.25 * R)
    bx2, by2 = tf((1.04 - asw) * R, 3.0 * R)
    fb.capsule(bx1, by1, bx2, by2, 0.28 * R, depth=1.5 * R)

    # helmet dome on top
    fb.sphere(cx, cy + 0.16 * R, 0.88 * R, 0.90 * R, depth=2.4 * R)

    # -------------------------------------------------- shading
    nx, ny, nz = fb.normals(strength=1.6)
    diff = np.clip((nx * LX + ny * LY + nz * LZ - 0.25) * 1.4, 0.0, 1.0)
    poster = 5
    bands = (np.floor(diff * poster) + 0.5) / poster
    # suit albedo low — mostly dark silhouette; small ambient floor
    tone = 0.008 + 0.028 * bands

    sil = fb.silhouette(thresh=1.0)
    # soften silhouette edge
    sil = blur(sil, 1.2)

    # rim light: fresnel edge toward the light side
    fres = (1.0 - nz) ** 2.6
    side = np.clip(nx * 0.85 - ny * 0.25, 0.0, 1.0)
    rim = np.clip(fres * side * 2.6, 0, 1) * sil

    # suit texture: subtle noise mottling so surfaces aren't airbrush-flat
    texnoise = fbm(W, H, octaves=4, base=48, seed=int(cx) % 1000)
    tone *= 0.42 + 1.15 * texnoise
    # fabric ribbing: fine horizontal stripes with depth attenuation
    rib = 0.90 + 0.10 * np.sin(ys_grid * 2.1 + texnoise * 6.0)
    tone *= rib

    suit = np.zeros((H, W, 3))
    suit[:, :, 0] = tone * 1.18
    suit[:, :, 1] = tone * 0.80
    suit[:, :, 2] = tone * 0.96
    rimcol = np.zeros((H, W, 3))
    rimcol[:, :, 0] = rim * 0.95
    rimcol[:, :, 1] = rim * 0.05
    rimcol[:, :, 2] = rim * 0.22
    part = suit + rimcol * 1.35

    veil = 1.0 - 0.85 * depth
    alpha = sil * veil
    # fog-veil color matches surrounding fog
    for c, fc in enumerate([fog_r, fog_g, fog_b]):
        veilcol = fc * (0.55 + 0.45 * texnoise) if c == 0 else fc
        pass
    for c in range(3):
        img[:, :, c] = img[:, :, c] * (1 - alpha) + part[:, :, c] * alpha

    # -------------------------------------------------- details
    det = 1.0 - 0.85 * depth

    # visor: inset dark band with glow reflection; shaped like a wide capsule
    vx0, vy0 = tf(-0.46 * R, 0.16 * R)
    vx1, vy1 = tf(0.46 * R, 0.16 * R)
    vfb = FigureBuilder(W, H)
    vfb.capsule(vx0, vy0, vx1, vy1, 0.24 * R, depth=1.0)
    vm = blur(vfb.silhouette(0.3), 1.5)
    visor_dark = 0.020
    # reflection of the glow across the visor, stronger right side
    refl = np.clip(1 - ((xs_grid - (cx + 0.22 * R)) / (0.5 * R)) ** 2 - ((ys_grid - (cy - 0.05 * R)) / (0.35 * R)) ** 2, 0, 1)
    refl = refl ** 1.6 * 0.65
    va = vm * det
    # glassy specular streak near the visor top edge on the light side
    streak_pos = np.sqrt((xs_grid - (cx + 0.18 * R)) ** 2 + (ys_grid - (cy + 0.02 * R)) ** 2) / (0.30 * R)
    streak = np.clip(1 - streak_pos, 0, 1) ** 3.5 * 0.85 * vm
    vr = visor_dark * 1.25 + refl + streak
    vg = visor_dark * 0.70 + refl * 0.10 + streak * 0.35
    vb = visor_dark * 0.90 + refl * 0.20 + streak * 0.55
    for c, vc in enumerate([vr, vg, vb]):
        img[:, :, c] = img[:, :, c] * (1 - va) + vc * va

    # chest control panel
    px, py = tf(0.04 * R, 1.85 * R)
    pm = blur(FigureBuilder(W, H).silhouette(0), 1)  # placeholder no-op
    pfb = FigureBuilder(W, H)
    pfb.box(px, py, 0.24 * R, 0.14 * R, depth=1.0)
    pm = blur(pfb.silhouette(0.2), 1.0)
    pa = pm * det * 0.9
    for c, vc in enumerate([0.055, 0.035, 0.045]):
        img[:, :, c] = img[:, :, c] * (1 - pa) + vc * pa
    # panel lights
    lights = [(-0.09, -0.03, (0.95, 0.12, 0.30)), (0.09, -0.03, (0.15, 0.85, 0.45)), (0.0, 0.05, (0.9, 0.55, 0.10))]
    for ldx, ldy, lcol in lights:
        lxpos, lypos = px + ldx * R, py + ldy * R
        lfb = FigureBuilder(W, H)
        lfb.sphere(lxpos, lypos, 0.030 * R, 0.030 * R, depth=1.0)
        lm = blur(lfb.silhouette(0.2), 1.2)
        la = np.clip(lm * det, 0, 1)
        for c in range(3):
            img[:, :, c] = img[:, :, c] * (1 - la) + lcol[c] * la
        # tiny glow around each light
        gd = np.sqrt((xs_grid - lxpos) ** 2 + (ys_grid - lypos) ** 2) / (0.10 * R)
        lg = np.clip(1 - gd, 0, 1) ** 2.5 * 0.30 * det
        for c in range(3):
            img[:, :, c] += lg * lcol[c]

    # shoulder lamp (right shoulder) with violet bloom
    lamp_x, lamp_y = tf(0.72 * R, 1.02 * R)
    lfb = FigureBuilder(W, H)
    lfb.sphere(lamp_x, lamp_y, 0.085 * R, 0.085 * R, depth=1.0)
    lm = blur(lfb.silhouette(0.2), 1.0)
    la = lm * det
    lamp_col = (0.60, 0.30, 0.95)
    for c in range(3):
        img[:, :, c] = img[:, :, c] * (1 - la) + lamp_col[c] * la
    bd = np.sqrt((xs_grid - lamp_x) ** 2 + (ys_grid - lamp_y) ** 2) / (0.42 * R)
    bloom = np.clip(1 - bd, 0, 1) ** 2.6 * 0.55 * det
    for c in range(3):
        img[:, :, c] += bloom * lamp_col[c]


print('figure far')
draw_figure(W * 0.44, H * 0.24, H * 0.026, depth=0.85, lean=0.05, pose=2.1)
print('figure mid')
draw_figure(W * 0.30, H * 0.36, H * 0.052, depth=0.55, lean=-0.03, pose=0.9)
print('figure near')
draw_figure(W * 0.66, H * 0.34, H * 0.135, depth=0.0, lean=0.02, pose=0.0)

# foreground fog drifting over legs
print('foreground fog')
fog_near = fbm(W // 2, H // 2, octaves=6, base=3, seed=23)
fog_near = np.asarray(Image.fromarray((fog_near * 255).astype(np.uint8)).resize((W, H), Image.BILINEAR)).astype(np.float64) / 255.0
fog_near = blur(fog_near, 5)
floor2 = smoothstep(0.52, 1.0, vgrad)
nf = np.clip((fog_near - 0.32) * 1.6, 0, 1) * floor2 * 0.85
img[:, :, 0] = img[:, :, 0] * (1 - nf) + (fog_r * 0.92) * nf
img[:, :, 1] = img[:, :, 1] * (1 - nf) + (fog_g * 0.92) * nf
img[:, :, 2] = img[:, :, 2] * (1 - nf) + (fog_b * 0.92) * nf

# grade: gentle s-curve + grain
print('grade')
out = np.clip(img, 0, 1)
out = out * out * (3 - 2 * out) * 0.30 + out * 0.70
steps = 30.0
out = np.clip((np.floor(out * steps) + 0.5) / steps, 0, 1) * 0.94 + out * 0.06
grain = rng.normal(0, 0.010, (H, W, 1))
out = np.clip(out + grain, 0, 1)

img_out = (np.clip(out, 0, 1) * 255).astype(np.uint8)
im = Image.fromarray(img_out)
im.save(OUT, quality=90)
print('saved', OUT, OUT.stat().st_size)
