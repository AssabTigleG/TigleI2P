# Learnings

Engineering conventions distilled from TigleI2P development and verification. Points are strictly chronological, single-sentence imperatives without categorical subheadings.

## 2026-12-07

1. Pass `/Gs65536` in `build.bat` and `CMakeLists.txt` when stack buffers exceed 4 KB under `/NODEFAULTLIB` so MSVC does not emit `__chkstk` linker errors.
2. Compile `src/crt_stubs.cpp` without `/GL` and compile with `/GR-` without C++ STL headers or `/EHsc` so zero CRT DLLs or `type_info` symbols are referenced under `/NODEFAULTLIB`.
3. Stop any running `TigleI2P.exe` process before running `build.bat` so `link.exe` can overwrite `bin\TigleI2P.exe` without `LNK1104`.
4. Use `SetWindowTheme(cb, L"", L"")` on checkboxes when Dark Mode is active so `WM_CTLCOLORSTATIC` renders white text instead of black visual-style text.
5. Handle `WM_CTLCOLOREDIT` alongside `WM_CTLCOLORLISTBOX` when using `CBS_DROPDOWN` comboboxes in Dark Mode so editable text fields remain readable.
6. Keep `WM_SIZE` and preview resize paths non-blocking (`InvalidateRect(..., FALSE)` without reloading GDI+ bitmaps) and blit from the cached `HBITMAP` so window resizing and wheel zoom/pan stay instant.
7. Register Windows Explorer context menu verbs via an out-of-process COM `IDropTarget` (`LocalServer32`) + `MultiSelectModel = "Player"` + `SubCommands` on both `SystemFileAssociations\image` and `Directory` so >15 selected files and folders work in one process.
8. Allocate COM server objects (`TigleDropTarget`, `TigleClassFactory`) on the stack inside `RunComDropServer` rather than at namespace scope so MSVC `/NODEFAULTLIB` never emits `.CRT$XCU` static initializers.
9. Persist `MaxDimPx` and `TargetMbVal` as direct integers in `TigleI2P.ini` (with fallback to legacy `MaxDim`/`TargetMb` index keys) and read them via `ReadIniPdfOptions` so GUI, CLI, and context menu stay synchronized.
10. Apply bicubic downscaling (`InterpolationModeHighQualityBicubic`) before encoding and rolling per-page byte budgets (`EncodeImageAdaptive`) when `maxDimPx > 0` or `targetSizeMb > 0` so oversized images absorb compression while smaller images stay crisp.
