# Redshift Grid

A native Windows screen saver: two visored figures stand in a crimson fog field
while a monochrome grid of tiny glyphs slowly mutates around them, driven by
four interfering radial sine waves. Scanlines, film grain, and vignette complete
the composition.

The animated glyph field is a faithful reproduction of the motion model used by
the sign-in backdrop that inspired this project — an 11-pixel character grid
whose sixteen glyphs (`, . ~ ; r ! * $ / 0 & x < > ) e`) are selected per cell
from the same four-wave interference equation, with a randomized phase on every
launch. All artwork in this repository is original and procedurally generated;
nothing is copied from the inspiring site.

![animation](docs/screenshots/animation.gif)

The screen saver is a single native `.scr` executable written in C++17/Direct3D 11.
No Electron, no browser runtime, no installer dependencies, no background service.
The whole installer is under 500 KB.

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

The glyph field is resolution-independent: the grid is always 11 logical pixels,
so higher resolutions simply contain more cells. Detail crop at 100% scale —
the interference rings are regions where the wave equation selects dense or
sparse glyphs:

![glyph detail](docs/screenshots/detail-glyphs.png)

The helmeted figure with the interference field rendered over it:

![figure detail](docs/screenshots/detail-figure.png)

### Windowed test mode (`--window`)

Running `RedshiftGrid.scr --window` opens a resizable windowed version —
useful for testing without engaging the real fullscreen saver. Input does not
exit the window; close it normally.

![windowed](docs/screenshots/windowed.png)

*(the rendered content above is authentic renderer output; the window frame is
a composite illustration because the authoring machine's desktop was locked
during documentation)*

### Embedded preview mode (`/p`)

The Windows Screen Saver Settings dialog embeds the saver into its little
monitor preview by launching it with `/p <hwnd>`. Here the saver is embedded
into a test host window the same way — this is the exact code path the real
dialog uses:

![embedded preview](docs/screenshots/preview.png)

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

- **Glyph motion model.** Each cell of an 11 px grid is assigned one of 16
  glyphs by evaluating four radial sine waves (speeds 1×, 10×, 3×, 4× with
  different phase offsets) around the screen center. The waves make characters
  flip slowly in organic interference rings — the exact equation of the
  reference design. Cells are updated in a small dynamically-uploaded index
  texture rather than per-pixel trig, so the full effect costs almost nothing.
- **Original art.** `resources/art.jpg` is generated by
  `tools/generate_art.py`: fractal fog, two geometric rim-lit figures, visor
  glows and a distant beacon, composited in numpy. No external imagery.
- **Glyph atlas.** `tools/generate_glyph_atlas.py` renders the 16 glyphs in
  Geist Mono into a small texture atlas; the shader sprites them per cell.
- **Zero dependencies.** Everything is embedded as PE resources; the shader is
  compiled at runtime with D3DCompile; images decode through WIC.

## Performance

Rendering is a single fullscreen triangle sampling three small textures.
On normal hardware-accelerated systems it runs at native resolution at 60 fps
with negligible GPU use. On software-rasterized systems (Microsoft Basic Render
Driver) frame rate scales with resolution — expect roughly 20–25 fps at 4K —
which still preserves the motion faithfully because the animation is discrete
character mutation rather than continuous camera movement. Use `--scale` and
`--fps` if you want to trade sharpness for CPU time on such systems.

## Rebuild

Requirements: MinGW-w64 `g++`/`windres`, Python 3 with Pillow and numpy, and
WiX Toolset 6 on `PATH`.

```powershell
python tools/generate_art.py           # only when regenerating the artwork
python tools/generate_glyph_atlas.py   # only when changing the glyph font/atlas
python build.py                        # builds artifacts\RedshiftGrid.scr + MSI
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
- Geist Mono (used for the glyph atlas): SIL Open Font License 1.1 —
  see [resources/GeistMono-OFL.txt](resources/GeistMono-OFL.txt).
