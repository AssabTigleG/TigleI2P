# TigleI2P

Ultra-lightweight, zero-CRT native Win32/C++20 image-to-PDF converter.

## Features

- **Drag-and-Drop GUI**: Drop images or folders (sorted naturally via `StrCmpLogicalW`) onto the resizable, dark-mode-aware window, preview thumbnails, multi-select (`Ctrl+Click` / `Shift+Click`), sort (`A-Z`, `Date`, `Rev`), or use keyboard shortcuts (`Delete`, `Alt+Up/Down`, `Ctrl+O`, `Ctrl+S`).
- **Smart Image Pipeline**:
  - **EXIF Auto-Rotation**: Reads `PropertyTagOrientation` (`0x0112`) so phone photos appear upright.
  - **Transparent PNG/GIF Compositing**: Draws RGBA images onto white before encoding.
  - **Quality & Size Modes**: `1–100%` JPEG slider (`85%` default), **Lossless** (compact `/FlateDecode`), **Keep Original JPEG**, **Max Dimension** bicubic downscaling (`Original / 1920 / 1600 / 1280 / 1024 px`), and **Target PDF Size** (`Off / 2 / 5 / 10 / 20 MB` adaptive per-image budget).
- **Flexible Page Layout**:
  - **Page Size**: `Fit Image`, `A4`, `Letter` with `Auto / Portrait / Landscape` orientation and `0 / 10 / 20 / 36 pt` margins.
  - **DPI / Scaling**: `96 DPI`, `150 DPI`, `300 DPI`, or `Match 1st W` (uniform page width).
  - **Extras**: Optional `Page #` (`/Helvetica` Type1 numbering), `Split` (1 PDF per image), `Open` after export, `Menu` (Explorer right-click integration), `/Info` metadata, and `TigleI2P.ini` persistence.
- **CLI Support**:
  - `TigleI2P.exe <img1> [img2 ...] [-o out.pdf] [-q 85|100|75|50|lossless|passthrough] [-p fit|a4|letter] [-r auto|portrait|landscape] [-m 0..144] [-d 96|150|300] [--uniform-width] [-n] [--split]`
  - `TigleI2P.exe --install-context-menu` / `--uninstall-context-menu`
- **Minimal Footprint**: Standalone ~32 KB executable, zero CRT DLL dependencies (`/NODEFAULTLIB`), 64-bit PDF offsets, and on-demand `gdiplus.dll` loading.

## Build

```cmd
build.bat
```

Output: `bin\TigleI2P.exe`
