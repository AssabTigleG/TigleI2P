# Win32 & Zero-CRT Invariants

1. Link only standard Windows OS DLLs (`kernel32`, `user32`, `gdi32`, `comctl32`, `shell32`, `comdlg32`, `ole32`, `shlwapi`, `dwmapi`, `advapi32`, `uxtheme`) under `/NODEFAULTLIB /ENTRY:wWinMainCRTStartup`.
2. Load `gdiplus.dll` dynamically via `LoadLibraryW` / `GetProcAddress` in `pdf_writer.cpp` without requiring `gdiplus.lib`.
3. Keep `TigleI2P.exe` stack-safe under `/Gs65536` and allocate large batch buffers (`ExportTask`, `kMaxImages` path arrays) via `HeapAlloc(GetProcessHeap(), ...)` rather than on the stack.
4. Ensure all Explorer context menu verbs use `DropTarget` (`CLSID`) with `MultiSelectModel = "Player"` and clean up both `SystemFileAssociations\image\shell\TigleI2P`, `Directory\shell\TigleI2P`, and `HKCU\Software\Classes\CLSID\...` on uninstall.
