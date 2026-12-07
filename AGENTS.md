# AGENTS.md — TigleI2P

Ultra-lightweight native Win32/C++20 zero-CRT image-to-PDF converter (`bin/TigleI2P.exe`, ~56 KB, zero CRT DLL dependencies, GDI+ & COM `IDropTarget` shell integration).

---

## Mandatory Engineering Invariants

1. **Zero-CRT & Minimal Footprint**: Never introduce C++ STL (`<string>`, `<vector>`, `<filesystem>`), `/EHsc`, `/GR`, or CRT runtime DLLs; use `strutil.hpp`, `crt_stubs.cpp`, and Win32/GDI+/COM APIs.
2. **Verify Every Change**: Every code edit must compile cleanly with zero warnings via `.\build.bat` (stopping any running `TigleI2P.exe` first) and pass CLI or COM `DropTarget` smoke verification.
3. **Preserve User Governance**: Read `.agent/learning.md` and `.agent/rules/` before modifying PDF encoding, GDI+ scaling, UI layout/theming, COM shell verbs, or build files.

---

## Critical Commands

| Task | Command |
| :--- | :--- |
| **Build Release (`TigleI2P.exe`)** | `Stop-Process -Name TigleI2P -ErrorAction SilentlyContinue; .\build.bat` |
| **CMake Build** | `cmake -B build && cmake --build build --config Release` |
| **Check Binary Size** | `(Get-Item bin\TigleI2P.exe).Length` |
| **Verify Zero-CRT Imports** | `dumpbin /imports bin\TigleI2P.exe \| findstr /i .dll` |
| **Install Context Menu** | `.\bin\TigleI2P.exe --install-context-menu` |
| **Test CLI Export** | `.\bin\TigleI2P.exe img1.png img2.png -o out.pdf -q 65 --max-dim 1600 -t 5` |

---

## Architectural Rules Index

| Rule File | Scope |
| :--- | :--- |
| [`.agent/rules/code_intelligence.md`](file:///c:/Users/AssabTigle/Documents/GitHub/C++%20Projects/TigleI2P/.agent/rules/code_intelligence.md) | File editing tools, AST-first refactors, non-redundant reading |
| [`.agent/rules/concise_communication.md`](file:///c:/Users/AssabTigle/Documents/GitHub/C++%20Projects/TigleI2P/.agent/rules/concise_communication.md) | Ultra-concise responses, clickable `file:///` links, zero fluff |
| [`.agent/rules/win32_invariants.md`](file:///c:/Users/AssabTigle/Documents/GitHub/C++%20Projects/TigleI2P/.agent/rules/win32_invariants.md) | Zero-CRT `/NODEFAULTLIB`, `/Gs65536`, GDI+ PDF pipeline, Dark Mode, COM `DropTarget` |
| [`.agent/learning.md`](file:///c:/Users/AssabTigle/Documents/GitHub/C++%20Projects/TigleI2P/.agent/learning.md) | Chronological engineering lessons |
| [`AI_SLOP.md`](file:///c:/Users/AssabTigle/Documents/GitHub/C++%20Projects/TigleI2P/AI_SLOP.md) | Prohibited code and build anti-patterns |

---

## Module Architecture

- `src/main.cpp` — `wWinMainCRTStartup`, Win32 GUI (`LayoutControls`, `PreviewWndProc` zoom/pan, Dark Mode, `TigleI2P.ini`), CLI (`RunCli`), and out-of-process COM `IDropTarget` LocalServer (`RunComDropServer`) for >15-file & folder context menus.
- `src/pdf_writer.cpp` & `src/pdf_writer.hpp` — Dynamic `gdiplus.dll` loader, EXIF orientation rotation, RGBA white compositing, bicubic downscaling (`DownscaleImageIfNeeded`), adaptive rolling-budget encoding (`EncodeImageAdaptive`), FlateDecode IDAT / DCTDecode passthrough, and 64-bit PDF 1.4 writer.
- `src/strutil.hpp` & `src/crt_stubs.cpp` — Inline Win32 string/math helpers and non-`/GL` `memset`/`memcpy` stubs.
