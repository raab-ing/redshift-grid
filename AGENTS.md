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
