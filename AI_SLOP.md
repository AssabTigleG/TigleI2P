# AI_SLOP.md — Prohibited Engineering Anti-Patterns

1. Never include C++ STL headers (`<string>`, `<vector>`, `<filesystem>`, `<algorithm>`) or enable `/EHsc` or `/GR` in a zero-CRT `/NODEFAULTLIB` project.
2. Never use static registry `command` verbs (`"%1"`) for multi-file Explorer context menus; static verbs disappear past 15 files and spawn one process per file.
3. Never reload or re-decode GDI+ images inside `WM_SIZE` or `WM_PAINT` handlers; resize blitting must reuse the cached `HBITMAP`.
4. Never call `SetWindowTheme(cb, L"DarkMode_Explorer", nullptr)` on Win32 checkboxes when custom `WM_CTLCOLORSTATIC` white text is expected; clear the theme with `L"", L""` instead.
5. Never allocate COM server objects with virtual tables at namespace scope under `/NODEFAULTLIB`; instantiate them on the stack to avoid `.CRT$XCU` static initializer dependencies.
6. Never use fixed `CBS_DROPDOWNLIST` presets alone for numeric size/dimension caps when users need arbitrary pixel widths or target MB limits.
7. Never leave `TigleI2P.exe` running when invoking `build.bat`, causing `LNK1104` link failures.
8. Never use ad-hoc shell scripts (`sed`, `python -c`, PowerShell `-replace`) to edit source files; use `edit_file` or `write_file`.
