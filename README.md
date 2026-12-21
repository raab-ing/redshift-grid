# Redshift Grid

A native Windows screen saver: visored figures stand in a crimson fog field
while a monochrome grid of tiny glyphs mutates around them, driven by four
interfering radial sine waves. Scanlines and film grain complete the
composition.

The animated glyph field is a faithful reproduction of the motion model used
by the sign-in backdrop that inspired this project — reverse-engineered from
its JavaScript and verified by physically measuring the live animation across
timed frames. Same sixteen glyphs (`, . ~ ; r ! * $ / 0 & x < > ) e`), same
11-pixel character grid, same four-wave interference equation, same animation
clock. All artwork in this repository is original and procedurally generated;
nothing is copied from the inspiring site.

![animation](docs/screenshots/animation.gif)

The screen saver is a single native `.scr` executable written in C++17/Direct3D 11.
No Electron, no browser runtime, no installer dependencies, no background service.

## Install

Download `RedshiftGridSetup.msi` from the
[Releases](../../releases) page and run it, then:

1. Open **Settings → Personalization → Lock screen → Screen saver**
   (or run `control desk.cpl,,@screensaver`).
2. Choose **RedshiftGrid** in the screen saver drop-down.
3. Press **Preview** to test it, then **Apply**.

The executable and MSI are not code-signed, so Windows SmartScreen may show an
"unrecognized app" prompt — choose **More info → Run anyway**.

Manual installation also works: copy `RedshiftGrid.scr` to
`C:\Windows\System32` with administrator rights, then open Screen Saver Settings.

## Screenshots — every mode

### Fullscreen run mode (`/s`)

This is what Windows launches when the screensaver activates or when you press
**Preview** in Screen Saver Settings. The saver covers the full virtual screen
at native resolution; moving the mouse or pressing any key exits.

Captured at 3840×2160 (the exact renderer output):

[![fullscreen](docs/screenshots/fullscreen-web.jpg)](docs/screenshots/fullscreen-4k.jpg)
*(click for the full 4K frame; a 1920×1080 render is in
[fullscreen-1080p.jpg](docs/screenshots/fullscreen-1080p.jpg))*

The glyph field is resolution-independent: the grid is always 11 logical
pixels, so higher resolutions simply contain more cells. Detail crop at 100%
scale — the glyphs are rasterized as real vector text at the exact backing
resolution, never upscaled bitmaps:

![glyph detail](docs/screenshots/detail-glyphs.jpg)

The visored figure with the interference field rendered over it:

![figure detail](docs/screenshots/detail-figure.jpg)

### Windowed test mode (`--window`)

Running `RedshiftGrid.scr --window` opens a resizable windowed version —
useful for testing without engaging the real fullscreen saver. Input does not
exit the window; close it normally.

![windowed](docs/screenshots/windowed.jpg)

### Embedded preview mode (`/p`)

The Windows Screen Saver Settings dialog embeds the saver into its little
monitor preview by launching it with `/p <hwnd>`. Here the saver is embedded
into a test host window the same way — this is the exact code path the real
dialog uses:

![embedded preview](docs/screenshots/preview.jpg)

### Configuration dialog (`/c`)

Redshift Grid is zero-configuration. Pressing **Settings...** in the screen
saver dialog (or running `RedshiftGrid.scr /c`) shows:

![configure](docs/screenshots/configure.png)

## Command-line options

Standard screensaver arguments:

| Argument | Meaning |
|---|---|
| *(none)* or `/s` | Run fullscreen; exit on input |
| `/p <hwnd>` or `/p:<hwnd>` | Render embedded into the given parent window |
| `/c` | Show the configuration dialog |

Development and testing arguments (also usable together with `/s` or `/p`):

| Argument | Meaning |
|---|---|
| `--window` | Run in a resizable window instead of fullscreen |
| `--frames=N` | Exit automatically after N rendered frames |
| `--fps=N` | Override the frame-rate cap (default 60) |
| `--scale=F` | Render at fraction F of the output size, upscaled by DXGI (e.g. `--scale=0.5`) |
| `--uncapped` | Present without vsync throttling |
| `--bench` | Write `redshift-bench.txt` (frames, seconds, fps, dimensions) on exit |
| `--debuglog` | Write renderer diagnostics to `redshift-debug.log` |
| `--shot=path.png` | Render one frame offscreen and write it to a PNG, then exit |
| `--shottime=T` | Animation time in seconds used for `--shot` (default 8.0) |
| `--startphase=P` | Override the randomized start phase (reproducible shots) |
| `--size=WxH` | Window or shot dimensions (e.g. `--size=1920x1080`) |

Examples:

```powershell
# resizable windowed preview
.\RedshiftGrid.scr --window

# measure native fullscreen frame rate for 300 frames
.\RedshiftGrid.scr /s --frames=300 --bench

# produce a pixel-perfect render of any moment in the animation
.\RedshiftGrid.scr --shot=frame.png --shottime=12 --size=3840x2160
```

## How it works

### The motion model, as measured from the original

The reference site's animation is a canvas that redraws every frame with live
text (`fillText`), not sprites. Each cell of an 11 px grid is assigned one of
16 glyphs by evaluating four radial sine waves around the screen center:

```
v = sin((r - p) * .01) + sin((r - 10p) * .01 + pi/3)
  + sin((r - 3p) * .005 + 2pi/3) + sin((r - 4p) * .01 + pi/2)
glyph = charset[ floor( pow((v/4 + 1)/2, 0.9) * 16 ) ]
r = distance from screen center, p = (t mod 60) x 10
```

Reverse-engineering the minified source revealed the phase is **not** the raw
clock: it is `(t mod 60) × 10`, so the effective wave speeds are 10, 100, 30
and 40 px/s — ten times faster than a naive reading suggests. This was
verified by physically instrumenting the live page: hooking `fillText` in a
browser, recording glyph identity per cell across timed frames, and fitting
the observed flip cadence against the wave equation. The measured rate came
out at exactly 10.0 per second. Cells flip every 300 ms–1 s in organic
interference rings, which is what gives the field its restless shimmer.

This saver implements the identical equation and clock in
`src/main.cpp`, including the randomized start phase and the 60-second phase
wrap. Cells are updated in a small dynamically-uploaded index texture rather
than per-pixel trig, so the effect costs almost nothing per frame.

### Text is text, not images

The original renders live vector text every frame. The first version of this
saver baked glyphs into a small bitmap atlas, which pixelated when upscaled —
wrong. Now the 16 glyphs are rasterized at startup from the embedded Geist
Mono font with GDI (`DrawText`) at the **exact backing-resolution cell size**,
and re-rasterized whenever the backing scale changes. At native resolution
each glyph is a crisp vector-rasterized letterform; nothing is ever upscaled.

### DPI-aware resolution

The grid is specified in logical pixels (11 px cells), matching the website's
CSS-pixel sizing. The backing scale adapts to the monitor DPI (capped at 2×)
so the visual density and glyph size match the reference on scaled displays,
while the render target always covers the full native output resolution.

### Original artwork

`resources/art.jpg` is generated by `tools/generate_art2.py`: figures built
from merged height-field primitives (helmets, backpacks, ribbed suit limbs),
shaded with rim lighting, embedded in fractal-value-noise fog with scanline
grime, suit lamps and a distant beacon bloom — composited in numpy. The look
was iterated against the reference composition (figure scale, object position,
fog density, palette) while keeping every pixel original. No external imagery,
no copyrighted material.

### Zero dependencies

Everything is embedded as PE resources; the shader is compiled at runtime with
D3DCompile; images decode through WIC. The swapchain uses the native BGRA
format so the compositor never pays a per-frame conversion copy.

## Performance

Rendering is a single fullscreen triangle sampling three small textures.
On normal hardware-accelerated systems it runs at native resolution at 60 fps
with negligible GPU use. On software-rasterized systems (Microsoft Basic
Render Driver) frame rate scales with resolution — measured roughly 21 fps at
3840×2160 with everything at full quality. That still preserves the motion
faithfully: glyph flips happen at a ~3 Hz cadence, far below the frame rate,
so the animation reads identically. Use `--scale` and `--fps` if you want to
trade sharpness for CPU time on such systems — though measurements show
downscaling saves little, because composition cost dominates in software
rendering.

## Rebuild

Requirements: MinGW-w64 `g++`/`windres`, Python 3 with Pillow and numpy, and
WiX Toolset 6 on `PATH`.

```powershell
python tools/generate_art2.py   # only when regenerating the artwork
python build.py                 # builds artifacts\RedshiftGrid.scr + MSI
```

Useful verification commands:

```powershell
.\artifacts\RedshiftGrid.scr --window --frames=5
.\artifacts\RedshiftGrid.scr --shot=test.png --size=1920x1080
wix msi validate artifacts\RedshiftGridSetup.msi
```

## Licenses

- Redshift Grid source code and the procedurally generated artwork:
  [MIT License](LICENSE), © raab-ing.
- Geist Mono (embedded for runtime glyph rasterization): SIL Open Font
  License 1.1 — see [resources/GeistMono-OFL.txt](resources/GeistMono-OFL.txt).
