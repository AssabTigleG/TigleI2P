# TigleI2P

Ultra-lightweight, zero-CRT native Win32/C++20 image-to-PDF converter.

## Features

- **Drag-and-Drop GUI**: Drop `.png`, `.jpg`, `.jpeg`, `.bmp`, `.gif`, or `.tif` images onto the window (or click **Add Images...**), reorder pages, pick quality, and export.
- **CLI Support**:
  - `TigleI2P.exe img1.png img2.jpg -o out.pdf`
  - `TigleI2P.exe img1.png img2.jpg -q 100 -o out.pdf` (`85` default, `100`, `75`, `50`, or `lossless`)
  - If `-o` is omitted, saves `<first_image>.pdf` automatically.
- **Fit-to-Image Pages**: Each PDF page matches its image dimensions cleanly at 72 pt / 96 DPI.
- **Minimal Footprint**: Standalone ~30 KB executable, zero CRT DLL dependencies (`/NODEFAULTLIB`), and on-demand `gdiplus.dll` loading.

## Build

```cmd
build.bat
```

Output: `bin\TigleI2P.exe`
