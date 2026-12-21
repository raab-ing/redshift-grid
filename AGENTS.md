# Project notes

Build everything with:

```powershell
python build.py
```

Useful verification commands:

```powershell
.\artifacts\RedshiftGrid.scr --window --frames=5
.\artifacts\RedshiftGrid.scr --window
wix msi validate artifacts\RedshiftGridSetup.msi
```

The screen saver is native C++/Direct3D 11 in `src/main.cpp`. Installer source is `installer/Package.wxs`. Embedded resources are in `resources/app.rc`.

## Architecture notes

- Glyphs are rasterized at runtime from the embedded Geist Mono font
  (GDI `DrawText`) at the exact backing-resolution cell size — never ship a
  pre-baked atlas, it pixelates on upscale. Re-rasterizes when backing scale
  changes.
- The glyph motion replicates the reference site exactly:
  `phase = (t mod 60) x 10`, wave cycles 120/130/170/280 px, 11 px logical
  grid, glyph set `,.~;r!*$/0&x<>)e`. Physically measured on the live site —
  do not "fix" the x10, it is intentional fidelity.
- Swapchain format must stay `DXGI_FORMAT_B8G8R8A8_UNORM` — RGBA forces a
  per-frame compositor conversion copy (~15% perf loss measured at 4K).
- Downscaling backing resolution barely helps perf on software rendering
  (Microsoft Basic Render Driver) because composition cost dominates; native
  backing is both fastest-per-pixel and crispest.
- Artwork: `tools/generate_art2.py` (numpy height-field figures + fractal
  fog, slow render, several minutes). All art must stay procedurally
  generated — no external/copyrighted imagery, the repo is public.
- Documentation captures: `--shot` renders exact pixel-perfect frames;
  combine with `--startphase=P` for reproducible animation states across runs.
