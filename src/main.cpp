#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <uxtheme.h>

#include "pdf_writer.hpp"
#include "resource.h"
#include "strutil.hpp"

#pragma comment(lib, "kernel32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "uxtheme.lib")

namespace {

constexpr int kMaxImages = 1024;
constexpr wchar_t MAIN_CLASS[]    = L"TigleI2PMainWindowClass";
constexpr wchar_t PREVIEW_CLASS[] = L"TigleI2PPreviewClass";

constexpr int IDC_LIST      = 101;
constexpr int IDC_ADD       = 102;
constexpr int IDC_UP        = 103;
constexpr int IDC_DOWN      = 104;
constexpr int IDC_REMOVE    = 105;
constexpr int IDC_CLEAR     = 106;
constexpr int IDC_QUALITY   = 107;
constexpr int IDC_EXPORT    = 108;
constexpr int IDC_STATUS    = 109;
constexpr int IDC_PAGESIZE  = 110;
constexpr int IDC_ORIENT    = 111;
constexpr int IDC_MARGIN    = 112;
constexpr int IDC_SCALE     = 113;
constexpr int IDC_PAGENUM   = 114;
constexpr int IDC_SPLIT     = 115;
constexpr int IDC_SORT_NAME = 116;
constexpr int IDC_SORT_DATE = 117;
constexpr int IDC_SORT_REV  = 118;
constexpr int IDC_PREVIEW   = 119;
constexpr int IDC_OPENAFTER = 120;
constexpr int IDC_CTXMENU   = 121;
constexpr int IDC_QUALSLIDE = 122;
constexpr int IDC_QUALVAL   = 123;
constexpr int IDC_MAXDIM    = 124;
constexpr int IDC_TARGETMB  = 125;

constexpr UINT WM_APP_PROGRESS = WM_APP + 10;
constexpr UINT WM_APP_DONE     = WM_APP + 11;

struct ExportTask {
    HWND hwnd = nullptr;
    TigleI2P::PdfOptions opts;
    bool splitMode = false;
    bool openAfter = false;
    int count = 0;
    wchar_t outPath[MAX_PATH] = {};
    wchar_t paths[kMaxImages][MAX_PATH] = {};
    const wchar_t* ptrs[kMaxImages] = {};
};

bool g_exporting = false;
bool g_darkMode = false;
HBRUSH g_hDarkBgBrush = nullptr;
HBRUSH g_hDarkCtrlBrush = nullptr;
wchar_t g_lastDir[MAX_PATH] = {};

bool IsSystemDarkMode() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD val = 1, size = sizeof(val), type = 0;
    bool light = (RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, &type,
                                   reinterpret_cast<BYTE*>(&val), &size) == ERROR_SUCCESS &&
                  type == REG_DWORD && val == 1);
    RegCloseKey(hKey);
    return !light;
}

bool GetIniPath(wchar_t* outPath, size_t outCount) {
    DWORD len = GetModuleFileNameW(nullptr, outPath, static_cast<DWORD>(outCount));
    if (len == 0 || len >= outCount) return false;
    const wchar_t* lastSlash = TigleI2P::StrFindLast(outPath, L'\\');
    if (!lastSlash) return false;
    size_t idx = static_cast<size_t>((lastSlash + 1) - outPath);
    TigleI2P::StrCopy(outPath + idx, outCount - idx, L"TigleI2P.ini");
    return true;
}

void UpdateLastDirFromFile(const wchar_t* filePath) {
    if (!filePath || filePath[0] == L'\0') return;
    const wchar_t* lastSlash = TigleI2P::StrFindLast(filePath, L'\\');
    if (!lastSlash) return;
    size_t len = static_cast<size_t>(lastSlash - filePath);
    if (len > 0 && len < MAX_PATH) {
        for (size_t i = 0; i < len; ++i) g_lastDir[i] = filePath[i];
        g_lastDir[len] = L'\0';
    }
}

wchar_t g_paths[kMaxImages][MAX_PATH] = {};
const wchar_t* g_exportPtrs[kMaxImages] = {};
int g_pathCount = 0;
int g_skippedDuplicates = 0;

HWND g_hList = nullptr;
HWND g_hAdd = nullptr;
HWND g_hUp = nullptr;
HWND g_hDown = nullptr;
HWND g_hRem = nullptr;
HWND g_hClr = nullptr;
HWND g_hSortAZ = nullptr;
HWND g_hSortDate = nullptr;
HWND g_hSortRev = nullptr;
HWND g_hScale = nullptr;
HWND g_hPageNum = nullptr;
HWND g_hSplit = nullptr;
HWND g_hOpenAfter = nullptr;
HWND g_hCtxMenu = nullptr;
HWND g_hPreview = nullptr;
HBITMAP g_hPreviewBmp = nullptr;
int g_previewW = 0;
int g_previewH = 0;
int g_zoomPct = 100;
int g_panX = 0;
int g_panY = 0;
bool g_panDragging = false;
POINT g_panStart = {};
int g_panStartX = 0;
int g_panStartY = 0;
HWND g_hExp = nullptr;
HWND g_hQLbl = nullptr;
HWND g_hQuality = nullptr;
HWND g_hQualSlider = nullptr;
HWND g_hQualVal = nullptr;
HWND g_hPLbl = nullptr;
HWND g_hPageSize = nullptr;
HWND g_hOrient = nullptr;
HWND g_hMargin = nullptr;
HWND g_hMaxDim = nullptr;
HWND g_hTargetMb = nullptr;
HWND g_hStatus = nullptr;
HFONT g_hFont = nullptr;

void UpdateQualitySliderState() {
    int comp = static_cast<int>(SendMessageW(g_hQuality, CB_GETCURSEL, 0, 0));
    bool enableSlider = (comp == 0); // JPEG mode
    EnableWindow(g_hQualSlider, enableSlider);
    EnableWindow(g_hQualVal, enableSlider);

    int q = static_cast<int>(SendMessageW(g_hQualSlider, TBM_GETPOS, 0, 0));
    wchar_t buf[16] = {};
    wsprintfW(buf, L"%d%%", q);
    SetWindowTextW(g_hQualVal, buf);
}

int ExtractFirstInt(const wchar_t* s) {
    if (!s) return 0;
    while (*s && (*s < L'0' || *s > L'9')) ++s;
    if (!*s) return 0;
    int v = 0;
    while (*s >= L'0' && *s <= L'9') {
        if (v > 100000) break;
        v = v * 10 + (*s - L'0');
        ++s;
    }
    return v;
}

int ReadMaxDimComboValue(HWND hCb) {
    wchar_t buf[64] = {};
    GetWindowTextW(hCb, buf, 64);
    int v = ExtractFirstInt(buf);
    if (v <= 0) return 0;
    if (v < 100) v = 100;
    if (v > 8000) v = 8000;
    return v;
}

int ReadTargetMbComboValue(HWND hCb) {
    wchar_t buf[64] = {};
    GetWindowTextW(hCb, buf, 64);
    int v = ExtractFirstInt(buf);
    if (v <= 0) return 0;
    if (v > 2000) v = 2000;
    return v;
}

void ApplyMaxDimToCombo(HWND hCb, int px) {
    if (px <= 0) {
        SendMessageW(hCb, CB_SETCURSEL, 0, 0);
        return;
    }
    static const int kPresets[] = { 0, 2560, 1920, 1600, 1280, 1024, 800, 640 };
    for (int i = 1; i < 8; ++i) {
        if (kPresets[i] == px) {
            SendMessageW(hCb, CB_SETCURSEL, static_cast<WPARAM>(i), 0);
            return;
        }
    }
    wchar_t buf[32] = {};
    wsprintfW(buf, L"%d px", px);
    SetWindowTextW(hCb, buf);
}

void ApplyTargetMbToCombo(HWND hCb, int mb) {
    if (mb <= 0) {
        SendMessageW(hCb, CB_SETCURSEL, 0, 0);
        return;
    }
    static const int kPresets[] = { 0, 1, 2, 5, 10, 15, 20, 50 };
    for (int i = 1; i < 8; ++i) {
        if (kPresets[i] == mb) {
            SendMessageW(hCb, CB_SETCURSEL, static_cast<WPARAM>(i), 0);
            return;
        }
    }
    wchar_t buf[32] = {};
    wsprintfW(buf, L"%d MB", mb);
    SetWindowTextW(hCb, buf);
}

void LoadUiSettings() {
    wchar_t ini[MAX_PATH] = {};
    if (!GetIniPath(ini, MAX_PATH) || GetFileAttributesW(ini) == INVALID_FILE_ATTRIBUTES) return;

    auto setCombo = [&](HWND hCb, const wchar_t* key, int defVal) {
        int val = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", key, defVal, ini));
        int cnt = static_cast<int>(SendMessageW(hCb, CB_GETCOUNT, 0, 0));
        if (val >= 0 && val < cnt) SendMessageW(hCb, CB_SETCURSEL, static_cast<WPARAM>(val), 0);
    };
    setCombo(g_hQuality,  L"CompMode",    0);
    setCombo(g_hPageSize, L"PageSize",    0);
    setCombo(g_hOrient,   L"Orientation", 0);
    setCombo(g_hMargin,   L"Margin",      0);
    setCombo(g_hScale,    L"Scale",       0);

    int mdPx = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"MaxDimPx", -1, ini));
    if (mdPx < 0) {
        int oldMd = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"MaxDim", 0, ini));
        static const int kOldMaxDims[] = { 0, 1920, 1600, 1280, 1024 };
        mdPx = (oldMd >= 0 && oldMd < 5) ? kOldMaxDims[oldMd] : 0;
    }
    ApplyMaxDimToCombo(g_hMaxDim, mdPx);

    int tmMb = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"TargetMbVal", -1, ini));
    if (tmMb < 0) {
        int oldTm = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"TargetMb", 0, ini));
        static const int kOldTargets[] = { 0, 2, 5, 10, 20 };
        tmMb = (oldTm >= 0 && oldTm < 5) ? kOldTargets[oldTm] : 0;
    }
    ApplyTargetMbToCombo(g_hTargetMb, tmMb);

    int jq = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"JpegQuality", 85, ini));
    if (jq < 1) jq = 1;
    if (jq > 100) jq = 100;
    SendMessageW(g_hQualSlider, TBM_SETPOS, TRUE, static_cast<LPARAM>(jq));
    UpdateQualitySliderState();

    SendMessageW(g_hPageNum,   BM_SETCHECK, GetPrivateProfileIntW(L"TigleI2P", L"PageNum",   0, ini) ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hSplit,     BM_SETCHECK, GetPrivateProfileIntW(L"TigleI2P", L"Split",     0, ini) ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hOpenAfter, BM_SETCHECK, GetPrivateProfileIntW(L"TigleI2P", L"OpenAfter", 0, ini) ? BST_CHECKED : BST_UNCHECKED, 0);

    GetPrivateProfileStringW(L"TigleI2P", L"LastDir", L"", g_lastDir, MAX_PATH, ini);
}

void SaveUiSettings() {
    wchar_t ini[MAX_PATH] = {};
    if (!GetIniPath(ini, MAX_PATH)) return;

    auto saveInt = [&](const wchar_t* key, int val) {
        wchar_t buf[16] = {};
        wsprintfW(buf, L"%d", val);
        WritePrivateProfileStringW(L"TigleI2P", key, buf, ini);
    };
    saveInt(L"CompMode",    static_cast<int>(SendMessageW(g_hQuality,    CB_GETCURSEL, 0, 0)));
    saveInt(L"JpegQuality", static_cast<int>(SendMessageW(g_hQualSlider, TBM_GETPOS,     0, 0)));
    saveInt(L"PageSize",    static_cast<int>(SendMessageW(g_hPageSize,   CB_GETCURSEL, 0, 0)));
    saveInt(L"Orientation", static_cast<int>(SendMessageW(g_hOrient,   CB_GETCURSEL, 0, 0)));
    saveInt(L"Margin",      static_cast<int>(SendMessageW(g_hMargin,   CB_GETCURSEL, 0, 0)));
    saveInt(L"Scale",       static_cast<int>(SendMessageW(g_hScale,    CB_GETCURSEL, 0, 0)));
    saveInt(L"MaxDimPx",    ReadMaxDimComboValue(g_hMaxDim));
    saveInt(L"TargetMbVal", ReadTargetMbComboValue(g_hTargetMb));
    saveInt(L"PageNum",     (SendMessageW(g_hPageNum,   BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1 : 0);
    saveInt(L"Split",       (SendMessageW(g_hSplit,     BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1 : 0);
    saveInt(L"OpenAfter",   (SendMessageW(g_hOpenAfter, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1 : 0);
    if (g_lastDir[0] != L'\0') {
        WritePrivateProfileStringW(L"TigleI2P", L"LastDir", g_lastDir, ini);
    }
}

void ReadIniPdfOptions(TigleI2P::PdfOptions* opts, bool* openAfter) {
    if (openAfter) *openAfter = false;
    wchar_t ini[MAX_PATH] = {};
    if (!GetIniPath(ini, MAX_PATH) || GetFileAttributesW(ini) == INVALID_FILE_ATTRIBUTES) return;

    int comp = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"CompMode", 0, ini));
    opts->compression = (comp == 1) ? TigleI2P::CompressionMode::LosslessFlate :
                        (comp == 2) ? TigleI2P::CompressionMode::JpegPassthrough :
                                      TigleI2P::CompressionMode::Jpeg;

    int jq = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"JpegQuality", 85, ini));
    if (jq < 1) jq = 1;
    if (jq > 100) jq = 100;
    opts->jpegQuality = jq;

    int ps = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"PageSize", 0, ini));
    opts->pageSize = (ps == 1) ? TigleI2P::PageSizePreset::A4 :
                     (ps == 2) ? TigleI2P::PageSizePreset::Letter : TigleI2P::PageSizePreset::FitImage;

    int ori = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"Orientation", 0, ini));
    opts->orientation = (ori == 1) ? TigleI2P::OrientationMode::Portrait :
                        (ori == 2) ? TigleI2P::OrientationMode::Landscape : TigleI2P::OrientationMode::Auto;

    int mg = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"Margin", 0, ini));
    static const int kMargins[] = { 0, 10, 20, 36 };
    opts->marginPt = (mg >= 0 && mg < 4) ? kMargins[mg] : 0;

    int sc = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"Scale", 0, ini));
    if (sc == 1) opts->targetDpi = 150;
    else if (sc == 2) opts->targetDpi = 300;
    else if (sc == 3) opts->uniformWidth = true;

    int mdPx = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"MaxDimPx", -1, ini));
    if (mdPx < 0) {
        int md = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"MaxDim", 0, ini));
        static const int kMaxDims[] = { 0, 1920, 1600, 1280, 1024 };
        mdPx = (md >= 0 && md < 5) ? kMaxDims[md] : 0;
    }
    opts->maxDimPx = mdPx;

    int tmMb = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"TargetMbVal", -1, ini));
    if (tmMb < 0) {
        int tm = static_cast<int>(GetPrivateProfileIntW(L"TigleI2P", L"TargetMb", 0, ini));
        static const int kTargets[] = { 0, 2, 5, 10, 20 };
        tmMb = (tm >= 0 && tm < 5) ? kTargets[tm] : 0;
    }
    opts->targetSizeMb = tmMb;

    opts->pageNumbers = (GetPrivateProfileIntW(L"TigleI2P", L"PageNum", 0, ini) != 0);
    if (openAfter) *openAfter = (GetPrivateProfileIntW(L"TigleI2P", L"OpenAfter", 0, ini) != 0);
}

bool IsSupportedImageExt(const wchar_t* path) {
    const wchar_t* dot = TigleI2P::StrFindLast(path, L'.');
    if (!dot) return false;
    return TigleI2P::StrEqI(dot, L".png") ||
           TigleI2P::StrEqI(dot, L".jpg") ||
           TigleI2P::StrEqI(dot, L".jpeg") ||
           TigleI2P::StrEqI(dot, L".bmp") ||
           TigleI2P::StrEqI(dot, L".gif") ||
           TigleI2P::StrEqI(dot, L".tif") ||
           TigleI2P::StrEqI(dot, L".tiff");
}

void WriteStdout(const wchar_t* text) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!hOut || hOut == INVALID_HANDLE_VALUE) return;

    char utf8[1024] = {};
    int bytes = WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, sizeof(utf8) - 1, nullptr, nullptr);
    if (bytes > 1) {
        DWORD written = 0;
        WriteFile(hOut, utf8, static_cast<DWORD>(bytes - 1), &written, nullptr);
    }
}

bool ParseQualityArg(const wchar_t* s, TigleI2P::CompressionMode* outComp, int* outJpegQ) {
    if (TigleI2P::StrEqI(s, L"lossless") || TigleI2P::StrEqI(s, L"rgb")) {
        *outComp = TigleI2P::CompressionMode::LosslessFlate;
        return true;
    }
    if (TigleI2P::StrEqI(s, L"passthrough") || TigleI2P::StrEqI(s, L"keep")) {
        *outComp = TigleI2P::CompressionMode::JpegPassthrough;
        return true;
    }
    bool ok = false;
    int q = TigleI2P::ParseInt(s, &ok);
    if (ok && q >= 1 && q <= 100) {
        *outComp = TigleI2P::CompressionMode::Jpeg;
        *outJpegQ = q;
        return true;
    }
    return false;
}

void MakeDefaultPdfPath(const wchar_t* firstImage, wchar_t* outPdf, size_t outCount) {
    TigleI2P::StrCopy(outPdf, outCount, firstImage);
    const wchar_t* dot = TigleI2P::StrFindLast(outPdf, L'.');
    const wchar_t* slash = TigleI2P::StrFindLast(outPdf, L'\\');
    if (dot && (!slash || dot > slash)) {
        size_t idx = static_cast<size_t>(dot - outPdf);
        TigleI2P::StrCopy(outPdf + idx, outCount - idx, L".pdf");
    } else {
        size_t len = TigleI2P::StrLen(outPdf);
        TigleI2P::StrCopy(outPdf + len, outCount - len, L".pdf");
    }
}

void MakeBatchPdfPath(const wchar_t* firstImagePath, wchar_t* outPdf, size_t outCount) {
    const wchar_t* lastSlash = TigleI2P::StrFindLast(firstImagePath, L'\\');
    if (!lastSlash || lastSlash == firstImagePath) {
        MakeDefaultPdfPath(firstImagePath, outPdf, outCount);
        return;
    }
    size_t dirLen = static_cast<size_t>(lastSlash - firstImagePath);
    if (dirLen <= 2 && firstImagePath[1] == L':') {
        MakeDefaultPdfPath(firstImagePath, outPdf, outCount);
        return;
    }
    wchar_t dir[MAX_PATH] = {};
    if (dirLen >= MAX_PATH) dirLen = MAX_PATH - 1;
    for (size_t i = 0; i < dirLen; ++i) dir[i] = firstImagePath[i];
    dir[dirLen] = L'\0';

    const wchar_t* parentSlash = TigleI2P::StrFindLast(dir, L'\\');
    const wchar_t* folderName = parentSlash ? (parentSlash + 1) : dir;
    if (!folderName || folderName[0] == L'\0') {
        MakeDefaultPdfPath(firstImagePath, outPdf, outCount);
        return;
    }
    TigleI2P::StrCopy(outPdf, outCount, dir);
    size_t pos = TigleI2P::StrLen(outPdf);
    TigleI2P::StrCopy(outPdf + pos, outCount - pos, L"\\");
    pos = TigleI2P::StrLen(outPdf);
    TigleI2P::StrCopy(outPdf + pos, outCount - pos, folderName);
    pos = TigleI2P::StrLen(outPdf);
    TigleI2P::StrCopy(outPdf + pos, outCount - pos, L".pdf");
}

void AddImagePath(const wchar_t* path);
void SortPathRangeNatural(int startIdx, int endIdx);
void ScanFolderRecursive(const wchar_t* folder);

enum class ComDropMode {
    None = 0,
    SinglePdf,
    Compact5Mb,
    LosslessPdf,
    SplitPdf,
    OpenGui,
};

constexpr GUID kClsidDropSingle   = { 0x7B6E3A10, 0x4D2C, 0x4F8B, { 0x9A, 0x11, 0x2E, 0x8C, 0x01, 0xA2, 0xB3, 0x01 } };
constexpr GUID kClsidDropSplit    = { 0x7B6E3A10, 0x4D2C, 0x4F8B, { 0x9A, 0x11, 0x2E, 0x8C, 0x01, 0xA2, 0xB3, 0x02 } };
constexpr GUID kClsidDropGui      = { 0x7B6E3A10, 0x4D2C, 0x4F8B, { 0x9A, 0x11, 0x2E, 0x8C, 0x01, 0xA2, 0xB3, 0x03 } };
constexpr GUID kClsidDropCompact  = { 0x7B6E3A10, 0x4D2C, 0x4F8B, { 0x9A, 0x11, 0x2E, 0x8C, 0x01, 0xA2, 0xB3, 0x04 } };
constexpr GUID kClsidDropLossless = { 0x7B6E3A10, 0x4D2C, 0x4F8B, { 0x9A, 0x11, 0x2E, 0x8C, 0x01, 0xA2, 0xB3, 0x05 } };

constexpr wchar_t kClsidStrSingle[]   = L"{7B6E3A10-4D2C-4F8B-9A11-2E8C01A2B301}";
constexpr wchar_t kClsidStrSplit[]    = L"{7B6E3A10-4D2C-4F8B-9A11-2E8C01A2B302}";
constexpr wchar_t kClsidStrGui[]      = L"{7B6E3A10-4D2C-4F8B-9A11-2E8C01A2B303}";
constexpr wchar_t kClsidStrCompact[]  = L"{7B6E3A10-4D2C-4F8B-9A11-2E8C01A2B304}";
constexpr wchar_t kClsidStrLossless[] = L"{7B6E3A10-4D2C-4F8B-9A11-2E8C01A2B305}";

constexpr wchar_t kCtxMenuKey[]    = L"Software\\Classes\\SystemFileAssociations\\image\\shell\\TigleI2P";
constexpr wchar_t kCtxDirMenuKey[] = L"Software\\Classes\\Directory\\shell\\TigleI2P";
constexpr wchar_t kCtxCheckKey[]   = L"Software\\Classes\\SystemFileAssociations\\image\\shell\\TigleI2P\\shell\\02_Compact5Mb\\DropTarget";

bool SetRegStr(HKEY root, const wchar_t* subKey, const wchar_t* valName, const wchar_t* data) {
    HKEY hKey = nullptr;
    DWORD disp = 0;
    if (RegCreateKeyExW(root, subKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hKey, &disp) != ERROR_SUCCESS) {
        return false;
    }
    bool ok = (RegSetValueExW(hKey, valName, 0, REG_SZ, reinterpret_cast<const BYTE*>(data),
                              static_cast<DWORD>((TigleI2P::StrLen(data) + 1) * sizeof(wchar_t))) == ERROR_SUCCESS);
    RegCloseKey(hKey);
    return ok;
}

bool IsContextMenuInstalled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kCtxCheckKey, 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    RegCloseKey(hKey);
    return true;
}

bool InstallContextMenu() {
    wchar_t exePath[MAX_PATH] = {};
    DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return false;

    struct VerbDef {
        const wchar_t* subName;
        const wchar_t* label;
        const wchar_t* clsidStr;
        const wchar_t* cliFlag;
    };
    const VerbDef verbs[] = {
        { L"01_SinglePdf",  L"Convert to PDF (Single File)",      kClsidStrSingle,   L"--com-drop-single"   },
        { L"02_Compact5Mb", L"Convert to Compact PDF (<= 5 MB)",  kClsidStrCompact,  L"--com-drop-compact"  },
        { L"03_Lossless",   L"Convert to PDF (Lossless)",         kClsidStrLossless, L"--com-drop-lossless" },
        { L"04_SplitPdf",   L"Convert to Separate PDFs",          kClsidStrSplit,    L"--com-drop-split"    },
        { L"05_OpenGui",    L"Open in TigleI2P",                  kClsidStrGui,      L"--com-drop-gui"      },
    };

    bool ok = true;
    for (const auto& v : verbs) {
        wchar_t clsKey[128] = {};
        wsprintfW(clsKey, L"Software\\Classes\\CLSID\\%s\\LocalServer32", v.clsidStr);
        wchar_t cmd[MAX_PATH + 32] = {};
        wsprintfW(cmd, L"\"%s\" %s", exePath, v.cliFlag);
        ok &= SetRegStr(HKEY_CURRENT_USER, clsKey, nullptr, cmd);
    }

    const wchar_t* roots[] = { kCtxMenuKey, kCtxDirMenuKey };
    for (const wchar_t* rootKey : roots) {
        SHDeleteKeyW(HKEY_CURRENT_USER, rootKey);
        ok &= SetRegStr(HKEY_CURRENT_USER, rootKey, L"MUIVerb", L"TigleI2P");
        ok &= SetRegStr(HKEY_CURRENT_USER, rootKey, L"Icon", exePath);
        ok &= SetRegStr(HKEY_CURRENT_USER, rootKey, L"SubCommands", L"");
        ok &= SetRegStr(HKEY_CURRENT_USER, rootKey, L"MultiSelectModel", L"Player");

        for (const auto& v : verbs) {
            wchar_t verbKey[256] = {};
            wsprintfW(verbKey, L"%s\\shell\\%s", rootKey, v.subName);
            ok &= SetRegStr(HKEY_CURRENT_USER, verbKey, nullptr, v.label);
            ok &= SetRegStr(HKEY_CURRENT_USER, verbKey, L"MUIVerb", v.label);
            ok &= SetRegStr(HKEY_CURRENT_USER, verbKey, L"Icon", exePath);
            ok &= SetRegStr(HKEY_CURRENT_USER, verbKey, L"MultiSelectModel", L"Player");

            wchar_t dtKey[280] = {};
            wsprintfW(dtKey, L"%s\\DropTarget", verbKey);
            ok &= SetRegStr(HKEY_CURRENT_USER, dtKey, L"CLSID", v.clsidStr);
        }
    }
    return ok;
}

bool UninstallContextMenu() {
    SHDeleteKeyW(HKEY_CURRENT_USER, kCtxMenuKey);
    SHDeleteKeyW(HKEY_CURRENT_USER, kCtxDirMenuKey);
    const wchar_t* clsids[] = {
        kClsidStrSingle, kClsidStrCompact, kClsidStrLossless, kClsidStrSplit, kClsidStrGui
    };
    for (const wchar_t* c : clsids) {
        wchar_t clsKey[128] = {};
        wsprintfW(clsKey, L"Software\\Classes\\CLSID\\%s", c);
        SHDeleteKeyW(HKEY_CURRENT_USER, clsKey);
    }
    return true;
}

constexpr GUID kIidIUnknown      = { 0x00000000, 0x0000, 0x0000, { 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
constexpr GUID kIidIClassFactory = { 0x00000001, 0x0000, 0x0000, { 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
constexpr GUID kIidIDropTarget   = { 0x00000122, 0x0000, 0x0000, { 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

bool GuidEq(REFIID a, REFIID b) {
    const auto* pa = reinterpret_cast<const unsigned int*>(&a);
    const auto* pb = reinterpret_cast<const unsigned int*>(&b);
    return pa[0] == pb[0] && pa[1] == pb[1] && pa[2] == pb[2] && pa[3] == pb[3];
}

class TigleDropTarget final : public IDropTarget {
public:
    ComDropMode mode = ComDropMode::SinglePdf;
    bool handled = false;
    bool openGui = false;
    int exitCode = 0;

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (GuidEq(riid, kIidIUnknown) || GuidEq(riid, kIidIDropTarget)) {
            *ppv = static_cast<IDropTarget*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return 1; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }

    STDMETHODIMP DragEnter(IDataObject*, DWORD, POINTL, DWORD* pdwEffect) override {
        if (pdwEffect) *pdwEffect = DROPEFFECT_COPY;
        return S_OK;
    }
    STDMETHODIMP DragOver(DWORD, POINTL, DWORD* pdwEffect) override {
        if (pdwEffect) *pdwEffect = DROPEFFECT_COPY;
        return S_OK;
    }
    STDMETHODIMP DragLeave() override { return S_OK; }

    STDMETHODIMP Drop(IDataObject* pDataObj, DWORD, POINTL, DWORD* pdwEffect) override {
        if (pdwEffect) *pdwEffect = DROPEFFECT_COPY;
        handled = true;
        if (!pDataObj) {
            exitCode = 1;
            PostQuitMessage(1);
            return E_INVALIDARG;
        }

        FORMATETC fmt = { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        STGMEDIUM stg = {};
        if (SUCCEEDED(pDataObj->GetData(&fmt, &stg))) {
            HDROP hDrop = static_cast<HDROP>(GlobalLock(stg.hGlobal));
            if (hDrop) {
                UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
                g_pathCount = 0;
                for (UINT i = 0; i < count && g_pathCount < kMaxImages; ++i) {
                    wchar_t path[MAX_PATH] = {};
                    if (DragQueryFileW(hDrop, i, path, MAX_PATH)) {
                        DWORD attr = GetFileAttributesW(path);
                        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
                            ScanFolderRecursive(path);
                        } else {
                            AddImagePath(path);
                        }
                    }
                }
                GlobalUnlock(stg.hGlobal);
            }
            ReleaseStgMedium(&stg);
        }

        if (g_pathCount > 1) {
            SortPathRangeNatural(0, g_pathCount);
        }

        if (g_pathCount == 0) {
            exitCode = 1;
            PostQuitMessage(1);
            return S_OK;
        }

        if (mode == ComDropMode::OpenGui) {
            openGui = true;
            PostQuitMessage(0);
            return S_OK;
        }

        TigleI2P::PdfOptions opts;
        bool openAfter = false;
        ReadIniPdfOptions(&opts, &openAfter);

        if (mode == ComDropMode::Compact5Mb) {
            opts.compression = TigleI2P::CompressionMode::Jpeg;
            opts.jpegQuality = 65;
            opts.maxDimPx = 1600;
            opts.targetSizeMb = 5;
        } else if (mode == ComDropMode::LosslessPdf) {
            opts.compression = TigleI2P::CompressionMode::LosslessFlate;
            opts.targetSizeMb = 0;
        }

        if (mode == ComDropMode::SplitPdf) {
            int okCount = 0;
            for (int i = 0; i < g_pathCount; ++i) {
                wchar_t singleOut[MAX_PATH] = {};
                MakeDefaultPdfPath(g_paths[i], singleOut, MAX_PATH);
                const wchar_t* ptr = g_paths[i];
                if (TigleI2P::BuildPdfFromImages(&ptr, 1, singleOut, opts) > 0) {
                    ++okCount;
                }
            }
            exitCode = (okCount > 0) ? 0 : 1;
        } else {
            wchar_t outPdf[MAX_PATH] = {};
            if (g_pathCount == 1) {
                MakeDefaultPdfPath(g_paths[0], outPdf, MAX_PATH);
            } else {
                MakeBatchPdfPath(g_paths[0], outPdf, MAX_PATH);
            }
            for (int i = 0; i < g_pathCount; ++i) {
                g_exportPtrs[i] = g_paths[i];
            }
            int pages = TigleI2P::BuildPdfFromImages(g_exportPtrs, g_pathCount, outPdf, opts);
            if (pages > 0 && openAfter) {
                ShellExecuteW(nullptr, L"open", outPdf, nullptr, nullptr, SW_SHOWNORMAL);
            }
            exitCode = (pages > 0) ? 0 : 1;
        }

        PostQuitMessage(exitCode);
        return S_OK;
    }
};

class TigleClassFactory final : public IClassFactory {
public:
    TigleDropTarget* target = nullptr;

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (GuidEq(riid, kIidIUnknown) || GuidEq(riid, kIidIClassFactory)) {
            *ppv = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return 1; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }

    STDMETHODIMP CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppv) override {
        if (pUnkOuter) return CLASS_E_NOAGGREGATION;
        return target->QueryInterface(riid, ppv);
    }
    STDMETHODIMP LockServer(BOOL) override { return S_OK; }
};

int RunComDropServer(ComDropMode mode) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        return 1;
    }

    TigleDropTarget dropTarget;
    dropTarget.mode = mode;
    TigleClassFactory factory;
    factory.target = &dropTarget;

    const GUID& clsid = (mode == ComDropMode::Compact5Mb)  ? kClsidDropCompact :
                        (mode == ComDropMode::LosslessPdf) ? kClsidDropLossless :
                        (mode == ComDropMode::SplitPdf)    ? kClsidDropSplit :
                        (mode == ComDropMode::OpenGui)     ? kClsidDropGui : kClsidDropSingle;

    DWORD regCookie = 0;
    if (FAILED(CoRegisterClassObject(clsid, &factory, CLSCTX_LOCAL_SERVER, REGCLS_SINGLEUSE, &regCookie))) {
        CoUninitialize();
        return 1;
    }

    UINT_PTR timerId = SetTimer(nullptr, 0, 15000, nullptr);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_TIMER && !dropTarget.handled) {
            PostQuitMessage(0);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (timerId) KillTimer(nullptr, timerId);

    CoRevokeClassObject(regCookie);
    CoUninitialize();
    return dropTarget.openGui ? -1 : dropTarget.exitCode;
}

int RunCli(int argc, wchar_t** argv) {
    AttachConsole(ATTACH_PARENT_PROCESS);

    const wchar_t* inputs[kMaxImages] = {};
    int inputCount = 0;
    const wchar_t* outPdf = nullptr;
    bool splitMode = false;
    TigleI2P::PdfOptions opts;

    for (int i = 1; i < argc; ++i) {
        if ((TigleI2P::StrEqI(argv[i], L"-o") || TigleI2P::StrEqI(argv[i], L"/o")) && i + 1 < argc) {
            outPdf = argv[++i];
        } else if ((TigleI2P::StrEqI(argv[i], L"-q") || TigleI2P::StrEqI(argv[i], L"/q")) && i + 1 < argc) {
            if (!ParseQualityArg(argv[++i], &opts.compression, &opts.jpegQuality)) {
                WriteStdout(L"Invalid quality. Use: 1..100, lossless, or passthrough.\r\n");
                return 1;
            }
        } else if ((TigleI2P::StrEqI(argv[i], L"-p") || TigleI2P::StrEqI(argv[i], L"/p")) && i + 1 < argc) {
            const wchar_t* p = argv[++i];
            if (TigleI2P::StrEqI(p, L"a4")) opts.pageSize = TigleI2P::PageSizePreset::A4;
            else if (TigleI2P::StrEqI(p, L"letter")) opts.pageSize = TigleI2P::PageSizePreset::Letter;
            else opts.pageSize = TigleI2P::PageSizePreset::FitImage;
        } else if ((TigleI2P::StrEqI(argv[i], L"-r") || TigleI2P::StrEqI(argv[i], L"/r")) && i + 1 < argc) {
            const wchar_t* r = argv[++i];
            if (TigleI2P::StrEqI(r, L"portrait")) opts.orientation = TigleI2P::OrientationMode::Portrait;
            else if (TigleI2P::StrEqI(r, L"landscape")) opts.orientation = TigleI2P::OrientationMode::Landscape;
            else opts.orientation = TigleI2P::OrientationMode::Auto;
        } else if ((TigleI2P::StrEqI(argv[i], L"-m") || TigleI2P::StrEqI(argv[i], L"/m")) && i + 1 < argc) {
            bool ok = false;
            int m = TigleI2P::ParseInt(argv[++i], &ok);
            if (ok && m >= 0 && m <= 144) opts.marginPt = m;
        } else if ((TigleI2P::StrEqI(argv[i], L"-d") || TigleI2P::StrEqI(argv[i], L"/d")) && i + 1 < argc) {
            bool ok = false;
            int d = TigleI2P::ParseInt(argv[++i], &ok);
            if (ok && d >= 36 && d <= 1200) opts.targetDpi = d;
        } else if ((TigleI2P::StrEqI(argv[i], L"--max-dim") || TigleI2P::StrEqI(argv[i], L"-w")) && i + 1 < argc) {
            bool ok = false;
            int md = TigleI2P::ParseInt(argv[++i], &ok);
            if (ok && md >= 100 && md <= 8000) opts.maxDimPx = md;
        } else if ((TigleI2P::StrEqI(argv[i], L"-t") || TigleI2P::StrEqI(argv[i], L"--target-mb")) && i + 1 < argc) {
            bool ok = false;
            int tm = TigleI2P::ParseInt(argv[++i], &ok);
            if (ok && tm >= 1 && tm <= 2000) opts.targetSizeMb = tm;
        } else if (TigleI2P::StrEqI(argv[i], L"--uniform-width") || TigleI2P::StrEqI(argv[i], L"/uniform")) {
            opts.uniformWidth = true;
        } else if (TigleI2P::StrEqI(argv[i], L"--page-numbers") || TigleI2P::StrEqI(argv[i], L"-n") || TigleI2P::StrEqI(argv[i], L"/n")) {
            opts.pageNumbers = true;
        } else if (TigleI2P::StrEqI(argv[i], L"--split") || TigleI2P::StrEqI(argv[i], L"/split")) {
            splitMode = true;
        } else if (TigleI2P::StrEqI(argv[i], L"--install-context-menu")) {
            bool ok = InstallContextMenu();
            WriteStdout(ok ? L"Installed Explorer context menu.\r\n" : L"Failed to install context menu.\r\n");
            return ok ? 0 : 1;
        } else if (TigleI2P::StrEqI(argv[i], L"--uninstall-context-menu")) {
            bool ok = UninstallContextMenu();
            WriteStdout(ok ? L"Removed Explorer context menu.\r\n" : L"Failed to remove context menu.\r\n");
            return ok ? 0 : 1;
        } else if (TigleI2P::StrEqI(argv[i], L"-h") || TigleI2P::StrEqI(argv[i], L"/h") ||
                   TigleI2P::StrEqI(argv[i], L"--help") || TigleI2P::StrEqI(argv[i], L"/?")) {
            WriteStdout(L"Usage: TigleI2P.exe <img1> [img2 ...] [-o out.pdf] [-q 1..100|lossless|passthrough] [-p fit|a4|letter] [-r auto|portrait|landscape] [-m 0..144] [-d 96|150|300] [--uniform-width] [-n] [--split]\r\n");
            return 0;
        } else if (inputCount < kMaxImages) {
            inputs[inputCount++] = argv[i];
        }
    }

    if (inputCount == 0) {
        WriteStdout(L"No input images specified.\r\n");
        return 1;
    }

    if (splitMode) {
        int okCount = 0;
        for (int i = 0; i < inputCount; ++i) {
            wchar_t singleOut[MAX_PATH] = {};
            MakeDefaultPdfPath(inputs[i], singleOut, MAX_PATH);
            if (TigleI2P::BuildPdfFromImages(&inputs[i], 1, singleOut, opts) > 0) {
                ++okCount;
            }
        }
        if (okCount == 0) {
            WriteStdout(L"Failed to create PDFs.\r\n");
            return 1;
        }
        wchar_t msg[128] = {};
        wsprintfW(msg, L"Created %d individual PDF%s\r\n", okCount, (okCount == 1) ? L"" : L"s");
        WriteStdout(msg);
        return 0;
    }

    wchar_t defaultOut[MAX_PATH] = {};
    if (!outPdf) {
        MakeDefaultPdfPath(inputs[0], defaultOut, MAX_PATH);
        outPdf = defaultOut;
    }

    int pages = TigleI2P::BuildPdfFromImages(inputs, inputCount, outPdf, opts);
    if (pages <= 0) {
        WriteStdout(L"Failed to create PDF.\r\n");
        return 1;
    }

    wchar_t msg[384] = {};
    wsprintfW(msg, L"Created %s (%d page%s)\r\n", outPdf, pages, (pages == 1) ? L"" : L"s");
    WriteStdout(msg);
    return 0;
}

void UpdateStatusCount() {
    if (!g_hStatus) return;
    wchar_t buf[160] = {};
    if (g_pathCount == 0) {
        TigleI2P::StrCopy(buf, _countof(buf), L"Drop images here or click Add Images...");
    } else if (g_skippedDuplicates > 0) {
        wsprintfW(buf, L"%d image%s ready (%d duplicate%s skipped)",
                  g_pathCount, (g_pathCount == 1) ? L"" : L"s",
                  g_skippedDuplicates, (g_skippedDuplicates == 1) ? L"" : L"s");
    } else {
        wsprintfW(buf, L"%d image%s ready to export", g_pathCount, (g_pathCount == 1) ? L"" : L"s");
    }
    SetWindowTextW(g_hStatus, buf);
}

int g_selItems[kMaxImages] = {};
void SwapPaths(int a, int b);

void UpdatePreview() {
    if (!g_hPreview) return;
    if (g_hPreviewBmp) {
        DeleteObject(g_hPreviewBmp);
        g_hPreviewBmp = nullptr;
    }
    g_previewW = 0;
    g_previewH = 0;
    g_zoomPct = 100;
    g_panX = 0;
    g_panY = 0;
    g_panDragging = false;

    int sel = -1;
    int count = static_cast<int>(SendMessageW(g_hList, LB_GETSELCOUNT, 0, 0));
    if (count > 0) {
        SendMessageW(g_hList, LB_GETSELITEMS, 1, reinterpret_cast<LPARAM>(&sel));
    }
    if (sel >= 0 && sel < g_pathCount) {
        g_hPreviewBmp = TigleI2P::CreatePreviewBitmap(g_paths[sel], 1600, &g_previewW, &g_previewH);
    }
    InvalidateRect(g_hPreview, nullptr, FALSE);
}

void ComputePreviewFit(int boxW, int boxH, int* outFitW, int* outFitH) {
    int fitW = boxW;
    int fitH = boxH;
    if (static_cast<unsigned long long>(g_previewW) * boxH >=
        static_cast<unsigned long long>(boxW) * g_previewH) {
        fitH = static_cast<int>((static_cast<unsigned long long>(boxW) * g_previewH + g_previewW / 2) / g_previewW);
    } else {
        fitW = static_cast<int>((static_cast<unsigned long long>(boxH) * g_previewW + g_previewH / 2) / g_previewH);
    }
    *outFitW = (fitW < 1) ? 1 : fitW;
    *outFitH = (fitH < 1) ? 1 : fitH;
}

void ClampPreviewPan(int boxW, int boxH, int drawW, int drawH) {
    int maxX = (drawW > boxW) ? ((drawW - boxW) / 2) : 0;
    int maxY = (drawH > boxH) ? ((drawH - boxH) / 2) : 0;
    if (g_panX < -maxX) g_panX = -maxX;
    if (g_panX > maxX)  g_panX = maxX;
    if (g_panY < -maxY) g_panY = -maxY;
    if (g_panY > maxY)  g_panY = maxY;
}

LRESULT CALLBACK PreviewWndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_ERASEBKGND:
            return 1;

        case WM_SETCURSOR:
            if (g_hPreviewBmp && g_zoomPct > 100) {
                SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                return TRUE;
            }
            break;

        case WM_MOUSEWHEEL: {
            if (!g_hPreviewBmp || g_previewW <= 0 || g_previewH <= 0) return 0;
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            int next = (delta > 0) ? ((g_zoomPct * 5 + 2) / 4) : ((g_zoomPct * 4 + 2) / 5);
            if (delta > 0 && next < g_zoomPct + 25) next = g_zoomPct + 25;
            if (delta < 0 && next > g_zoomPct - 25) next = g_zoomPct - 25;
            if (next < 100) next = 100;
            if (next > 800) next = 800;

            if (next != g_zoomPct) {
                g_zoomPct = next;
                if (g_zoomPct == 100) {
                    g_panX = 0;
                    g_panY = 0;
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        case WM_LBUTTONDOWN: {
            SetFocus(hwnd);
            if (g_hPreviewBmp && g_zoomPct > 100) {
                g_panDragging = true;
                g_panStart.x = static_cast<short>(LOWORD(lParam));
                g_panStart.y = static_cast<short>(HIWORD(lParam));
                g_panStartX = g_panX;
                g_panStartY = g_panY;
                SetCapture(hwnd);
            }
            return 0;
        }

        case WM_MOUSEMOVE: {
            if (g_panDragging) {
                int cx = static_cast<short>(LOWORD(lParam));
                int cy = static_cast<short>(HIWORD(lParam));
                g_panX = g_panStartX + (cx - g_panStart.x);
                g_panY = g_panStartY + (cy - g_panStart.y);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        case WM_LBUTTONUP: {
            if (g_panDragging) {
                g_panDragging = false;
                ReleaseCapture();
            }
            return 0;
        }

        case WM_LBUTTONDBLCLK: {
            if (g_zoomPct != 100 || g_panX != 0 || g_panY != 0) {
                g_zoomPct = 100;
                g_panX = 0;
                g_panY = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc = {};
            GetClientRect(hwnd, &rc);
            int boxW = rc.right;
            int boxH = rc.bottom;
            if (boxW > 0 && boxH > 0) {
                HDC hdcBack = CreateCompatibleDC(hdc);
                HBITMAP hbmBack = CreateCompatibleBitmap(hdc, boxW, boxH);
                HGDIOBJ oldBack = SelectObject(hdcBack, hbmBack);

                COLORREF bg = g_darkMode ? RGB(38, 38, 38) : GetSysColor(COLOR_WINDOW);
                HBRUSH hBr = CreateSolidBrush(bg);
                FillRect(hdcBack, &rc, hBr);
                DeleteObject(hBr);

                if (g_hPreviewBmp && g_previewW > 0 && g_previewH > 0) {
                    int fitW = 0, fitH = 0;
                    ComputePreviewFit(boxW, boxH, &fitW, &fitH);

                    int drawW = (fitW * g_zoomPct + 50) / 100;
                    int drawH = (fitH * g_zoomPct + 50) / 100;
                    if (drawW < 1) drawW = 1;
                    if (drawH < 1) drawH = 1;

                    ClampPreviewPan(boxW, boxH, drawW, drawH);
                    int dx = (boxW - drawW) / 2 + g_panX;
                    int dy = (boxH - drawH) / 2 + g_panY;

                    HDC hdcSrc = CreateCompatibleDC(hdc);
                    HGDIOBJ oldSrc = SelectObject(hdcSrc, g_hPreviewBmp);
                    SetStretchBltMode(hdcBack, HALFTONE);
                    SetBrushOrgEx(hdcBack, 0, 0, nullptr);
                    StretchBlt(hdcBack, dx, dy, drawW, drawH, hdcSrc, 0, 0, g_previewW, g_previewH, SRCCOPY);
                    SelectObject(hdcSrc, oldSrc);
                    DeleteDC(hdcSrc);

                    if (g_zoomPct > 100) {
                        wchar_t zBuf[16] = {};
                        wsprintfW(zBuf, L"%d%%", g_zoomPct);
                        HGDIOBJ oldFont = SelectObject(hdcBack, g_hFont);
                        RECT badge = { boxW - 52, 6, boxW - 6, 24 };
                        SetBkMode(hdcBack, OPAQUE);
                        SetBkColor(hdcBack, RGB(28, 28, 28));
                        SetTextColor(hdcBack, RGB(240, 240, 240));
                        DrawTextW(hdcBack, zBuf, -1, &badge, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                        SelectObject(hdcBack, oldFont);
                    }
                }

                BitBlt(hdc, 0, 0, boxW, boxH, hdcBack, 0, 0, SRCCOPY);
                SelectObject(hdcBack, oldBack);
                DeleteObject(hbmBack);
                DeleteDC(hdcBack);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

void RefreshListBox(int selectIdx) {
    SendMessageW(g_hList, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < g_pathCount; ++i) {
        SendMessageW(g_hList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(g_paths[i]));
    }
    if (selectIdx >= 0 && selectIdx < g_pathCount) {
        SendMessageW(g_hList, LB_SETSEL, TRUE, static_cast<LPARAM>(selectIdx));
    }
    UpdateStatusCount();
    UpdatePreview();
}

void MoveSelectedUp() {
    int count = static_cast<int>(SendMessageW(g_hList, LB_GETSELCOUNT, 0, 0));
    if (count <= 0 || count > kMaxImages) return;
    SendMessageW(g_hList, LB_GETSELITEMS, static_cast<WPARAM>(count), reinterpret_cast<LPARAM>(g_selItems));
    if (g_selItems[0] <= 0) return;

    for (int i = 0; i < count; ++i) {
        int idx = g_selItems[i];
        SwapPaths(idx, idx - 1);
        g_selItems[i] = idx - 1;
    }
    RefreshListBox(-1);
    for (int i = 0; i < count; ++i) {
        SendMessageW(g_hList, LB_SETSEL, TRUE, static_cast<LPARAM>(g_selItems[i]));
    }
}

void MoveSelectedDown() {
    int count = static_cast<int>(SendMessageW(g_hList, LB_GETSELCOUNT, 0, 0));
    if (count <= 0 || count > kMaxImages) return;
    SendMessageW(g_hList, LB_GETSELITEMS, static_cast<WPARAM>(count), reinterpret_cast<LPARAM>(g_selItems));
    if (g_selItems[count - 1] >= g_pathCount - 1) return;

    for (int i = count - 1; i >= 0; --i) {
        int idx = g_selItems[i];
        SwapPaths(idx, idx + 1);
        g_selItems[i] = idx + 1;
    }
    RefreshListBox(-1);
    for (int i = 0; i < count; ++i) {
        SendMessageW(g_hList, LB_SETSEL, TRUE, static_cast<LPARAM>(g_selItems[i]));
    }
}

void RemoveSelected() {
    int count = static_cast<int>(SendMessageW(g_hList, LB_GETSELCOUNT, 0, 0));
    if (count <= 0 || count > kMaxImages) return;
    SendMessageW(g_hList, LB_GETSELITEMS, static_cast<WPARAM>(count), reinterpret_cast<LPARAM>(g_selItems));

    int firstSel = g_selItems[0];
    int writeIdx = 0;
    int selCursor = 0;
    for (int readIdx = 0; readIdx < g_pathCount; ++readIdx) {
        if (selCursor < count && g_selItems[selCursor] == readIdx) {
            ++selCursor;
        } else {
            if (writeIdx != readIdx) {
                TigleI2P::StrCopy(g_paths[writeIdx], MAX_PATH, g_paths[readIdx]);
            }
            ++writeIdx;
        }
    }
    g_pathCount = writeIdx;
    RefreshListBox((firstSel < g_pathCount) ? firstSel : (g_pathCount - 1));
}

void AddImagePath(const wchar_t* path) {
    if (!path || path[0] == L'\0' || g_pathCount >= kMaxImages) return;
    if (!IsSupportedImageExt(path)) return;
    for (int i = 0; i < g_pathCount; ++i) {
        if (TigleI2P::StrEqI(g_paths[i], path)) {
            ++g_skippedDuplicates;
            return;
        }
    }
    TigleI2P::StrCopy(g_paths[g_pathCount++], MAX_PATH, path);
}

void SwapPaths(int a, int b) {
    wchar_t tmp[MAX_PATH] = {};
    TigleI2P::StrCopy(tmp, MAX_PATH, g_paths[a]);
    TigleI2P::StrCopy(g_paths[a], MAX_PATH, g_paths[b]);
    TigleI2P::StrCopy(g_paths[b], MAX_PATH, g_paths[a] /* overwritten below */);
    TigleI2P::StrCopy(g_paths[b], MAX_PATH, tmp);
}

void SortPathRangeNatural(int startIdx, int endIdx) {
    for (int i = startIdx; i < endIdx; ++i) {
        for (int j = i + 1; j < endIdx; ++j) {
            if (StrCmpLogicalW(g_paths[i], g_paths[j]) > 0) {
                SwapPaths(i, j);
            }
        }
    }
}

void SortByDate() {
    FILETIME times[kMaxImages] = {};
    for (int i = 0; i < g_pathCount; ++i) {
        WIN32_FILE_ATTRIBUTE_DATA fad = {};
        if (GetFileAttributesExW(g_paths[i], GetFileExInfoStandard, &fad)) {
            times[i] = fad.ftLastWriteTime;
        }
    }
    for (int i = 0; i < g_pathCount; ++i) {
        for (int j = i + 1; j < g_pathCount; ++j) {
            if (CompareFileTime(&times[i], &times[j]) > 0) {
                FILETIME tmp = times[i];
                times[i] = times[j];
                times[j] = tmp;
                SwapPaths(i, j);
            }
        }
    }
}

void ReversePaths() {
    for (int i = 0, j = g_pathCount - 1; i < j; ++i, --j) {
        SwapPaths(i, j);
    }
}

void ScanFolderRecursive(const wchar_t* folder) {
    if (!folder || g_pathCount >= kMaxImages) return;
    wchar_t pattern[MAX_PATH] = {};
    wsprintfW(pattern, L"%s\\*", folder);

    WIN32_FIND_DATAW fd = {};
    HANDLE hFind = FindFirstFileW(pattern, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;

    do {
        if (TigleI2P::StrEq(fd.cFileName, L".") || TigleI2P::StrEq(fd.cFileName, L"..")) {
            continue;
        }
        wchar_t full[MAX_PATH] = {};
        wsprintfW(full, L"%s\\%s", folder, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            ScanFolderRecursive(full);
        } else {
            AddImagePath(full);
        }
    } while (g_pathCount < kMaxImages && FindNextFileW(hFind, &fd));

    FindClose(hFind);
}

void OnAddImages(HWND hwnd) {
    constexpr DWORD kBufChars = 16384;
    auto* fileBuf = static_cast<wchar_t*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, kBufChars * sizeof(wchar_t)));
    if (!fileBuf) return;

    OPENFILENAMEW ofn = { sizeof(ofn) };
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"Images (*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = kBufChars;
    ofn.lpstrInitialDir = (g_lastDir[0] != L'\0') ? g_lastDir : nullptr;
    ofn.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (GetOpenFileNameW(&ofn)) {
        g_skippedDuplicates = 0;
        const wchar_t* p = fileBuf;
        size_t firstLen = TigleI2P::StrLen(p);
        const wchar_t* next = p + firstLen + 1;
        if (*next == L'\0') {
            UpdateLastDirFromFile(p);
            AddImagePath(p);
        } else {
            TigleI2P::StrCopy(g_lastDir, MAX_PATH, p);
            while (*next != L'\0' && g_pathCount < kMaxImages) {
                wchar_t full[MAX_PATH] = {};
                wsprintfW(full, L"%s\\%s", p, next);
                AddImagePath(full);
                next += TigleI2P::StrLen(next) + 1;
            }
        }
        RefreshListBox(g_pathCount - 1);
    }

    HeapFree(GetProcessHeap(), 0, fileBuf);
}

void RefreshListBoxNow(int selectIdx) {
    RefreshListBox(selectIdx);
}

void ReadGuiOptions(TigleI2P::PdfOptions* opts) {
    int sel = static_cast<int>(SendMessageW(g_hQuality, CB_GETCURSEL, 0, 0));
    opts->compression = (sel == 1) ? TigleI2P::CompressionMode::LosslessFlate :
                        (sel == 2) ? TigleI2P::CompressionMode::JpegPassthrough :
                                     TigleI2P::CompressionMode::Jpeg;
    opts->jpegQuality = static_cast<int>(SendMessageW(g_hQualSlider, TBM_GETPOS, 0, 0));

    int psSel = static_cast<int>(SendMessageW(g_hPageSize, CB_GETCURSEL, 0, 0));
    opts->pageSize = (psSel == 1) ? TigleI2P::PageSizePreset::A4 :
                     (psSel == 2) ? TigleI2P::PageSizePreset::Letter : TigleI2P::PageSizePreset::FitImage;

    int orSel = static_cast<int>(SendMessageW(g_hOrient, CB_GETCURSEL, 0, 0));
    opts->orientation = (orSel == 1) ? TigleI2P::OrientationMode::Portrait :
                        (orSel == 2) ? TigleI2P::OrientationMode::Landscape : TigleI2P::OrientationMode::Auto;

    int mgSel = static_cast<int>(SendMessageW(g_hMargin, CB_GETCURSEL, 0, 0));
    static const int kMargins[] = { 0, 10, 20, 36 };
    opts->marginPt = (mgSel >= 0 && mgSel < 4) ? kMargins[mgSel] : 0;

    int scSel = static_cast<int>(SendMessageW(g_hScale, CB_GETCURSEL, 0, 0));
    if (scSel == 1) opts->targetDpi = 150;
    else if (scSel == 2) opts->targetDpi = 300;
    else if (scSel == 3) opts->uniformWidth = true;

    opts->maxDimPx = ReadMaxDimComboValue(g_hMaxDim);
    opts->targetSizeMb = ReadTargetMbComboValue(g_hTargetMb);

    opts->pageNumbers = (SendMessageW(g_hPageNum, BM_GETCHECK, 0, 0) == BST_CHECKED);
}

void OnExportProgress(int current, int total, void* userData) {
    HWND hwnd = static_cast<HWND>(userData);
    if (hwnd) {
        PostMessageW(hwnd, WM_APP_PROGRESS, static_cast<WPARAM>(current), static_cast<LPARAM>(total));
    }
}

DWORD WINAPI ExportWorkerProc(LPVOID param) {
    auto* task = static_cast<ExportTask*>(param);
    int resultCount = 0;

    if (task->splitMode) {
        for (int i = 0; i < task->count; ++i) {
            PostMessageW(task->hwnd, WM_APP_PROGRESS, static_cast<WPARAM>(i + 1), static_cast<LPARAM>(task->count));
            wchar_t singleOut[MAX_PATH] = {};
            MakeDefaultPdfPath(task->paths[i], singleOut, MAX_PATH);
            if (TigleI2P::BuildPdfFromImages(&task->ptrs[i], 1, singleOut, task->opts) > 0) {
                ++resultCount;
            }
        }
    } else {
        task->opts.progressFn = OnExportProgress;
        task->opts.progressUserData = task->hwnd;
        resultCount = TigleI2P::BuildPdfFromImages(task->ptrs, task->count, task->outPath, task->opts);
    }

    PostMessageW(task->hwnd, WM_APP_DONE, static_cast<WPARAM>(resultCount), reinterpret_cast<LPARAM>(task));
    return 0;
}

void OnExportPdf(HWND hwnd) {
    if (g_exporting || g_pathCount == 0) {
        if (g_pathCount == 0) {
            MessageBoxW(hwnd, L"Add at least one image first.", L"TigleI2P", MB_ICONINFORMATION | MB_OK);
        }
        return;
    }

    TigleI2P::PdfOptions opts;
    ReadGuiOptions(&opts);
    bool splitMode = (SendMessageW(g_hSplit, BM_GETCHECK, 0, 0) == BST_CHECKED);
    bool openAfter = (SendMessageW(g_hOpenAfter, BM_GETCHECK, 0, 0) == BST_CHECKED);

    wchar_t outPath[MAX_PATH] = {};
    if (!splitMode) {
        MakeDefaultPdfPath(g_paths[0], outPath, MAX_PATH);
        OPENFILENAMEW sfn = { sizeof(sfn) };
        sfn.hwndOwner = hwnd;
        sfn.lpstrFilter = L"PDF Document (*.pdf)\0*.pdf\0";
        sfn.lpstrDefExt = L"pdf";
        sfn.lpstrFile = outPath;
        sfn.nMaxFile = MAX_PATH;
        sfn.lpstrInitialDir = (g_lastDir[0] != L'\0') ? g_lastDir : nullptr;
        sfn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (!GetSaveFileNameW(&sfn)) return;
        UpdateLastDirFromFile(outPath);
    }

    auto* task = static_cast<ExportTask*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(ExportTask)));
    if (!task) return;

    task->hwnd = hwnd;
    task->opts = opts;
    task->splitMode = splitMode;
    task->openAfter = openAfter;
    task->count = g_pathCount;
    TigleI2P::StrCopy(task->outPath, MAX_PATH, outPath);
    for (int i = 0; i < g_pathCount; ++i) {
        TigleI2P::StrCopy(task->paths[i], MAX_PATH, g_paths[i]);
        task->ptrs[i] = task->paths[i];
    }

    g_exporting = true;
    EnableWindow(g_hExp, FALSE);
    EnableWindow(g_hAdd, FALSE);
    SetWindowTextW(g_hStatus, L"Starting export...");

    HANDLE hThread = CreateThread(nullptr, 0, ExportWorkerProc, task, 0, nullptr);
    if (hThread) {
        CloseHandle(hThread);
    } else {
        HeapFree(GetProcessHeap(), 0, task);
        g_exporting = false;
        EnableWindow(g_hExp, TRUE);
        EnableWindow(g_hAdd, TRUE);
    }
}

int S(int px, int dpi) {
    return MulDiv(px, dpi, 96);
}

void LayoutControls(HWND hwnd) {
    RECT rc = {};
    GetClientRect(hwnd, &rc);
    int w = rc.right;
    int h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    int dpi = static_cast<int>(GetDpiForWindow(hwnd));
    if (dpi <= 0) dpi = 96;

    int pad = S(12, dpi);
    int gap = S(8, dpi);
    int statusH = S(20, dpi);
    int bottomBarH = S(64, dpi);
    int contentBottom = h - pad - statusH - gap - bottomBarH;

    // Right pane gets ~38% of width (clamped 270..420 px at 96 DPI) for a large preview
    int rightW = (w * 38) / 100;
    if (rightW < S(270, dpi)) rightW = S(270, dpi);
    if (rightW > S(420, dpi)) rightW = S(420, dpi);
    int rightX = w - pad - rightW;
    int listW = rightX - pad - gap;
    if (listW < S(180, dpi)) listW = S(180, dpi);

    int listH = contentBottom - pad;
    if (listH < S(120, dpi)) listH = S(120, dpi);

    // Right pane vertical stack (bottom-up for controls, remaining top space for Preview)
    int expH = S(32, dpi);
    int expY = contentBottom - expH;
    int chkH = S(20, dpi);
    int chkRow2Y = expY - gap - chkH;
    int chkRow1Y = chkRow2Y - S(22, dpi);
    int btnH = S(26, dpi);
    int btnRow2Y = chkRow1Y - gap - btnH;
    int btnRow1Y = btnRow2Y - S(4, dpi) - btnH;
    int previewH = btnRow1Y - gap - pad;
    if (previewH < S(60, dpi)) previewH = S(60, dpi);

    HDWP hdwp = BeginDeferWindowPos(22);
    auto place = [&](HWND ctrl, int x, int y, int cw, int ch) {
        if (hdwp && ctrl) {
            hdwp = DeferWindowPos(hdwp, ctrl, nullptr, x, y, cw, ch, SWP_NOZORDER | SWP_NOACTIVATE);
        }
    };

    place(g_hList, pad, pad, listW, listH);
    place(g_hPreview, rightX, pad, rightW, previewH);

    // Action row 1: Add Images... | Remove | Clear
    int addW = (rightW - gap * 2) * 44 / 100;
    int remW = (rightW - gap * 2 - addW) / 2;
    int clrW = rightW - gap * 2 - addW - remW;
    place(g_hAdd, rightX, btnRow1Y, addW, btnH);
    place(g_hRem, rightX + addW + gap, btnRow1Y, remW, btnH);
    place(g_hClr, rightX + addW + gap + remW + gap, btnRow1Y, clrW, btnH);

    // Action row 2: Up | Down | A-Z | Date | Rev
    int miniGap = S(4, dpi);
    int uW = (rightW - miniGap * 4) / 5;
    int revW = rightW - (uW + miniGap) * 4;
    place(g_hUp,       rightX,                    btnRow2Y, uW, btnH);
    place(g_hDown,     rightX + (uW + miniGap),   btnRow2Y, uW, btnH);
    place(g_hSortAZ,   rightX + (uW + miniGap)*2, btnRow2Y, uW, btnH);
    place(g_hSortDate, rightX + (uW + miniGap)*3, btnRow2Y, uW, btnH);
    place(g_hSortRev,  rightX + (uW + miniGap)*4, btnRow2Y, revW, btnH);

    // Checkboxes 2x2 grid
    int halfW = (rightW - gap) / 2;
    place(g_hOpenAfter, rightX,              chkRow1Y, halfW, chkH);
    place(g_hCtxMenu,   rightX + halfW + gap, chkRow1Y, rightW - halfW - gap, chkH);
    place(g_hPageNum,   rightX,              chkRow2Y, halfW, chkH);
    place(g_hSplit,     rightX + halfW + gap, chkRow2Y, rightW - halfW - gap, chkH);

    place(g_hExp, rightX, expY, rightW, expH);

    // Bottom settings bar (2 clean rows spanning full width)
    int row1Y = contentBottom + gap;
    int row2Y = row1Y + S(32, dpi);
    int cbH = S(140, dpi);

    place(g_hQLbl,       pad,               row1Y + S(4, dpi), S(52, dpi), S(20, dpi));
    place(g_hQuality,    pad + S(54, dpi),  row1Y,             S(136, dpi), cbH);
    int sliderW = w - pad * 2 - S(54 + 136 + 8 + 44, dpi);
    if (sliderW < S(120, dpi)) sliderW = S(120, dpi);
    place(g_hQualSlider, pad + S(198, dpi), row1Y + S(1, dpi), sliderW, S(24, dpi));
    place(g_hQualVal,    w - pad - S(40, dpi), row1Y + S(4, dpi), S(40, dpi), S(20, dpi));

    place(g_hPLbl,     pad,               row2Y + S(4, dpi), S(52, dpi), S(20, dpi));
    place(g_hPageSize, pad + S(54, dpi),  row2Y,             S(100, dpi), cbH);
    place(g_hOrient,   pad + S(162, dpi), row2Y,             S(96, dpi), cbH);
    place(g_hMargin,   pad + S(266, dpi), row2Y,             S(74, dpi), cbH);
    place(g_hScale,    pad + S(348, dpi), row2Y,             S(102, dpi), cbH);
    place(g_hMaxDim,   pad + S(456, dpi), row2Y,             S(106, dpi), cbH);
    place(g_hTargetMb, pad + S(568, dpi), row2Y,             S(104, dpi), cbH);

    place(g_hStatus,   pad, h - pad - statusH + S(2, dpi), w - pad * 2, statusH);

    if (hdwp) {
        EndDeferWindowPos(hdwp);
    }
}

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_CREATE: {
            g_darkMode = IsSystemDarkMode();
            if (g_darkMode) {
                BOOL dark = TRUE;
                DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
                g_hDarkBgBrush = CreateSolidBrush(RGB(32, 32, 32));
                g_hDarkCtrlBrush = CreateSolidBrush(RGB(45, 45, 45));
            }

            int dpi = static_cast<int>(GetDpiForWindow(hwnd));
            if (dpi <= 0) dpi = 96;

            g_hFont = CreateFontW(-S(13, dpi), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

            HINSTANCE hInst = GetModuleHandleW(nullptr);
            g_hList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
                                      WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_EXTENDEDSEL | LBS_NOINTEGRALHEIGHT,
                                      S(12, dpi), S(12, dpi), S(380, dpi), S(268, dpi),
                                      hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LIST)), hInst, nullptr);

            g_hAdd = CreateWindowExW(0, L"BUTTON", L"Add Images...", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                       S(404, dpi), S(12, dpi), S(100, dpi), S(28, dpi),
                                       hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_ADD)), hInst, nullptr);
            g_hUp = CreateWindowExW(0, L"BUTTON", L"Up", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      0, 0, 10, 10,
                                      hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_UP)), hInst, nullptr);
            g_hDown = CreateWindowExW(0, L"BUTTON", L"Down", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                        S(404, dpi), S(74, dpi), S(100, dpi), S(26, dpi),
                                        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_DOWN)), hInst, nullptr);
            g_hRem = CreateWindowExW(0, L"BUTTON", L"Remove", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                       S(404, dpi), S(104, dpi), S(100, dpi), S(26, dpi),
                                       hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_REMOVE)), hInst, nullptr);
            g_hClr = CreateWindowExW(0, L"BUTTON", L"Clear", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                       S(404, dpi), S(134, dpi), S(100, dpi), S(26, dpi),
                                       hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CLEAR)), hInst, nullptr);

            g_hSortAZ = CreateWindowExW(0, L"BUTTON", L"A-Z", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                          S(404, dpi), S(164, dpi), S(32, dpi), S(24, dpi),
                                          hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SORT_NAME)), hInst, nullptr);
            g_hSortDate = CreateWindowExW(0, L"BUTTON", L"Date", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                            S(438, dpi), S(164, dpi), S(34, dpi), S(24, dpi),
                                            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SORT_DATE)), hInst, nullptr);
            g_hSortRev = CreateWindowExW(0, L"BUTTON", L"Rev", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                           S(474, dpi), S(164, dpi), S(30, dpi), S(24, dpi),
                                           hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SORT_REV)), hInst, nullptr);

            g_hQLbl = CreateWindowExW(0, L"STATIC", L"Quality:", WS_CHILD | WS_VISIBLE,
                                        S(12, dpi), S(292, dpi), S(50, dpi), S(22, dpi),
                                        hwnd, nullptr, hInst, nullptr);
            g_hQuality = CreateWindowExW(0, L"COMBOBOX", nullptr,
                                         WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                                         S(64, dpi), S(288, dpi), S(142, dpi), S(140, dpi),
                                         hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_QUALITY)), hInst, nullptr);

            SendMessageW(g_hQuality, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"JPEG"));
            SendMessageW(g_hQuality, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Lossless (Flate)"));
            SendMessageW(g_hQuality, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Keep Original JPEG"));
            SendMessageW(g_hQuality, CB_SETCURSEL, 0, 0);

            g_hQualSlider = CreateWindowExW(0, TRACKBAR_CLASSW, nullptr,
                                            WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_NOTICKS,
                                            S(178, dpi), S(288, dpi), S(104, dpi), S(24, dpi),
                                            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_QUALSLIDE)), hInst, nullptr);
            SendMessageW(g_hQualSlider, TBM_SETRANGE, TRUE, MAKELONG(1, 100));
            SendMessageW(g_hQualSlider, TBM_SETPOS, TRUE, 85);
            SendMessageW(g_hQualSlider, TBM_SETPAGESIZE, 0, 5);

            g_hQualVal = CreateWindowExW(0, L"STATIC", L"85%", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                           S(284, dpi), S(292, dpi), S(38, dpi), S(22, dpi),
                                           hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_QUALVAL)), hInst, nullptr);

            g_hPLbl = CreateWindowExW(0, L"STATIC", L"Page:", WS_CHILD | WS_VISIBLE,
                                        S(216, dpi), S(292, dpi), S(38, dpi), S(22, dpi),
                                        hwnd, nullptr, hInst, nullptr);
            g_hPageSize = CreateWindowExW(0, L"COMBOBOX", nullptr,
                                          WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                                          S(256, dpi), S(288, dpi), S(88, dpi), S(120, dpi),
                                          hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PAGESIZE)), hInst, nullptr);
            SendMessageW(g_hPageSize, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Fit Image"));
            SendMessageW(g_hPageSize, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"A4"));
            SendMessageW(g_hPageSize, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Letter"));
            SendMessageW(g_hPageSize, CB_SETCURSEL, 0, 0);

            g_hOrient = CreateWindowExW(0, L"COMBOBOX", nullptr,
                                        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                                        S(350, dpi), S(288, dpi), S(82, dpi), S(120, dpi),
                                        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_ORIENT)), hInst, nullptr);
            SendMessageW(g_hOrient, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Auto"));
            SendMessageW(g_hOrient, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Portrait"));
            SendMessageW(g_hOrient, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Landscape"));
            SendMessageW(g_hOrient, CB_SETCURSEL, 0, 0);

            g_hMargin = CreateWindowExW(0, L"COMBOBOX", nullptr,
                                        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                                        S(438, dpi), S(288, dpi), S(68, dpi), S(120, dpi),
                                        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_MARGIN)), hInst, nullptr);
            SendMessageW(g_hMargin, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"0 pt"));
            SendMessageW(g_hMargin, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"10 pt"));
            SendMessageW(g_hMargin, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"20 pt"));
            SendMessageW(g_hMargin, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"36 pt"));
            SendMessageW(g_hMargin, CB_SETCURSEL, 0, 0);

            g_hScale = CreateWindowExW(0, L"COMBOBOX", nullptr,
                                       WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                                       S(404, dpi), S(196, dpi), S(100, dpi), S(120, dpi),
                                       hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SCALE)), hInst, nullptr);
            SendMessageW(g_hScale, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"96 DPI"));
            SendMessageW(g_hScale, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"150 DPI"));
            SendMessageW(g_hScale, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"300 DPI"));
            SendMessageW(g_hScale, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Match 1st W"));
            SendMessageW(g_hScale, CB_SETCURSEL, 0, 0);

            g_hMaxDim = CreateWindowExW(0, L"COMBOBOX", nullptr,
                                        WS_CHILD | WS_VISIBLE | CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL,
                                        0, 0, 10, 10,
                                        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_MAXDIM)), hInst, nullptr);
            SendMessageW(g_hMaxDim, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Max: Original"));
            SendMessageW(g_hMaxDim, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Max: 2560 px"));
            SendMessageW(g_hMaxDim, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Max: 1920 px"));
            SendMessageW(g_hMaxDim, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Max: 1600 px"));
            SendMessageW(g_hMaxDim, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Max: 1280 px"));
            SendMessageW(g_hMaxDim, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Max: 1024 px"));
            SendMessageW(g_hMaxDim, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Max: 800 px"));
            SendMessageW(g_hMaxDim, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Max: 640 px"));
            SendMessageW(g_hMaxDim, CB_SETCURSEL, 0, 0);

            g_hTargetMb = CreateWindowExW(0, L"COMBOBOX", nullptr,
                                          WS_CHILD | WS_VISIBLE | CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL,
                                          0, 0, 10, 10,
                                          hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TARGETMB)), hInst, nullptr);
            SendMessageW(g_hTargetMb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Target: Off"));
            SendMessageW(g_hTargetMb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Target: 1 MB"));
            SendMessageW(g_hTargetMb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Target: 2 MB"));
            SendMessageW(g_hTargetMb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Target: 5 MB"));
            SendMessageW(g_hTargetMb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Target: 10 MB"));
            SendMessageW(g_hTargetMb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Target: 15 MB"));
            SendMessageW(g_hTargetMb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Target: 20 MB"));
            SendMessageW(g_hTargetMb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Target: 50 MB"));
            SendMessageW(g_hTargetMb, CB_SETCURSEL, 0, 0);

            g_hOpenAfter = CreateWindowExW(0, L"BUTTON", L"Open After", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                           0, 0, 10, 10,
                                           hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_OPENAFTER)), hInst, nullptr);
            g_hCtxMenu = CreateWindowExW(0, L"BUTTON", L"Context Menu", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                         0, 0, 10, 10,
                                         hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CTXMENU)), hInst, nullptr);
            g_hPageNum = CreateWindowExW(0, L"BUTTON", L"Page Numbers", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                         0, 0, 10, 10,
                                         hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PAGENUM)), hInst, nullptr);
            g_hPreview = CreateWindowExW(WS_EX_STATICEDGE, PREVIEW_CLASS, nullptr,
                                         WS_CHILD | WS_VISIBLE,
                                         0, 0, 10, 10,
                                         hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PREVIEW)), hInst, nullptr);
            g_hSplit = CreateWindowExW(0, L"BUTTON", L"Split 1:1", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                       S(458, dpi), S(224, dpi), S(50, dpi), S(22, dpi),
                                       hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SPLIT)), hInst, nullptr);

            g_hExp = CreateWindowExW(0, L"BUTTON", L"Export PDF...", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                       S(404, dpi), S(250, dpi), S(100, dpi), S(30, dpi),
                                       hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EXPORT)), hInst, nullptr);

            g_hStatus = CreateWindowExW(0, L"STATIC", L"Drop images here or click Add Images...",
                                        WS_CHILD | WS_VISIBLE | SS_LEFT | SS_PATHELLIPSIS,
                                        S(12, dpi), S(328, dpi), S(492, dpi), S(20, dpi),
                                        hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_STATUS)), hInst, nullptr);

            HWND ctrls[] = { g_hList, g_hAdd, g_hUp, g_hDown, g_hRem, g_hClr, g_hSortAZ, g_hSortDate, g_hSortRev,
                             g_hQLbl, g_hQuality, g_hQualSlider, g_hQualVal, g_hPLbl, g_hPageSize, g_hOrient, g_hMargin, g_hScale, g_hMaxDim, g_hTargetMb,
                             g_hOpenAfter, g_hCtxMenu, g_hPageNum, g_hSplit, g_hExp, g_hStatus };
            for (HWND c : ctrls) {
                SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_hFont), TRUE);
            }

            if (g_darkMode) {
                HWND darkThemed[] = { g_hList, g_hAdd, g_hUp, g_hDown, g_hRem, g_hClr, g_hSortAZ, g_hSortDate, g_hSortRev,
                                      g_hQuality, g_hPageSize, g_hOrient, g_hMargin, g_hScale, g_hMaxDim, g_hTargetMb, g_hExp };
                for (HWND c : darkThemed) {
                    SetWindowTheme(c, L"DarkMode_Explorer", nullptr);
                }
                // Clear visual-style theme on checkboxes so WM_CTLCOLORSTATIC renders white text
                HWND checks[] = { g_hOpenAfter, g_hCtxMenu, g_hPageNum, g_hSplit };
                for (HWND cb : checks) {
                    SetWindowTheme(cb, L"", L"");
                }
            }

            SendMessageW(g_hCtxMenu, BM_SETCHECK, IsContextMenuInstalled() ? BST_CHECKED : BST_UNCHECKED, 0);
            DragAcceptFiles(hwnd, TRUE);
            LoadUiSettings();
            UpdateQualitySliderState();
            LayoutControls(hwnd);
            if (g_pathCount > 0) {
                RefreshListBox(0);
            }
            return 0;
        }

        case WM_HSCROLL: {
            if (reinterpret_cast<HWND>(lParam) == g_hQualSlider) {
                UpdateQualitySliderState();
            }
            return 0;
        }

        case WM_SIZE: {
            LayoutControls(hwnd);
            InvalidateRect(g_hPreview, nullptr, FALSE);
            return 0;
        }

        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            int dpi = static_cast<int>(GetDpiForSystem());
            if (dpi <= 0) dpi = 96;
            mmi->ptMinTrackSize.x = S(700, dpi);
            mmi->ptMinTrackSize.y = S(460, dpi);
            return 0;
        }

        case WM_DROPFILES: {
            HDROP hDrop = reinterpret_cast<HDROP>(wParam);
            UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
            int beforeCount = g_pathCount;
            g_skippedDuplicates = 0;
            for (UINT i = 0; i < count && g_pathCount < kMaxImages; ++i) {
                wchar_t path[MAX_PATH] = {};
                if (DragQueryFileW(hDrop, i, path, MAX_PATH) > 0) {
                    DWORD attrs = GetFileAttributesW(path);
                    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
                        ScanFolderRecursive(path);
                    } else {
                        AddImagePath(path);
                    }
                }
            }
            DragFinish(hDrop);
            if (g_pathCount > beforeCount) {
                SortPathRangeNatural(beforeCount, g_pathCount);
            }
            RefreshListBox(g_pathCount - 1);
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam);

            switch (id) {
                case IDC_QUALITY:
                    if (HIWORD(wParam) == CBN_SELCHANGE) {
                        UpdateQualitySliderState();
                    }
                    break;
                case IDC_LIST:
                    if (HIWORD(wParam) == LBN_SELCHANGE) {
                        UpdatePreview();
                    }
                    break;
                case IDC_ADD:
                    OnAddImages(hwnd);
                    break;
                case IDC_UP:
                    MoveSelectedUp();
                    break;
                case IDC_DOWN:
                    MoveSelectedDown();
                    break;
                case IDC_REMOVE:
                    RemoveSelected();
                    break;
                case IDC_CLEAR:
                    g_pathCount = 0;
                    g_skippedDuplicates = 0;
                    RefreshListBox(-1);
                    break;
                case IDC_SORT_NAME:
                    SortPathRangeNatural(0, g_pathCount);
                    RefreshListBox(0);
                    break;
                case IDC_SORT_DATE:
                    SortByDate();
                    RefreshListBox(0);
                    break;
                case IDC_SORT_REV:
                    ReversePaths();
                    RefreshListBox(0);
                    break;
                case IDC_CTXMENU: {
                    bool want = (SendMessageW(g_hCtxMenu, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    bool ok = want ? InstallContextMenu() : UninstallContextMenu();
                    if (!ok) {
                        SendMessageW(g_hCtxMenu, BM_SETCHECK, want ? BST_UNCHECKED : BST_CHECKED, 0);
                    } else {
                        SetWindowTextW(g_hStatus, want ? L"Explorer context menu installed" : L"Explorer context menu removed");
                    }
                    break;
                }
                case IDC_EXPORT:
                    OnExportPdf(hwnd);
                    break;
            }
            return 0;
        }

        case WM_APP_PROGRESS: {
            wchar_t prog[96] = {};
            wsprintfW(prog, L"Exporting %d / %d...", static_cast<int>(wParam), static_cast<int>(lParam));
            SetWindowTextW(g_hStatus, prog);
            return 0;
        }

        case WM_APP_DONE: {
            auto* task = reinterpret_cast<ExportTask*>(lParam);
            int pages = static_cast<int>(wParam);
            g_exporting = false;
            EnableWindow(g_hExp, TRUE);
            EnableWindow(g_hAdd, TRUE);

            if (task) {
                if (task->splitMode) {
                    wchar_t msg[128] = {};
                    wsprintfW(msg, L"Exported %d individual PDF%s", pages, (pages == 1) ? L"" : L"s");
                    SetWindowTextW(g_hStatus, msg);
                } else if (pages > 0) {
                    wchar_t msg[384] = {};
                    const wchar_t* base = TigleI2P::StrFindLast(task->outPath, L'\\');
                    base = base ? (base + 1) : task->outPath;
                    wsprintfW(msg, L"Exported %d page%s to %s", pages, (pages == 1) ? L"" : L"s", base);
                    SetWindowTextW(g_hStatus, msg);
                    if (task->openAfter) {
                        ShellExecuteW(nullptr, L"open", task->outPath, nullptr, nullptr, SW_SHOWNORMAL);
                    }
                } else {
                    SetWindowTextW(g_hStatus, L"Export failed.");
                    MessageBoxW(hwnd, L"Failed to export PDF. Check file permissions and image formats.",
                                L"TigleI2P Error", MB_ICONERROR | MB_OK);
                }
                HeapFree(GetProcessHeap(), 0, task);
            }
            return 0;
        }

        case WM_ERASEBKGND: {
            if (g_darkMode && g_hDarkBgBrush) {
                RECT rc = {};
                GetClientRect(hwnd, &rc);
                FillRect(reinterpret_cast<HDC>(wParam), &rc, g_hDarkBgBrush);
                return 1;
            }
            break;
        }

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            if (g_darkMode && g_hDarkBgBrush) {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                SetTextColor(hdc, RGB(240, 240, 240));
                SetBkColor(hdc, RGB(32, 32, 32));
                return reinterpret_cast<LRESULT>(g_hDarkBgBrush);
            }
            break;
        }

        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLOREDIT: {
            if (g_darkMode && g_hDarkCtrlBrush) {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                SetTextColor(hdc, RGB(240, 240, 240));
                SetBkColor(hdc, RGB(45, 45, 45));
                return reinterpret_cast<LRESULT>(g_hDarkCtrlBrush);
            }
            break;
        }

        case WM_DESTROY: {
            SaveUiSettings();
            if (g_hDarkBgBrush) {
                DeleteObject(g_hDarkBgBrush);
                g_hDarkBgBrush = nullptr;
            }
            if (g_hDarkCtrlBrush) {
                DeleteObject(g_hDarkCtrlBrush);
                g_hDarkCtrlBrush = nullptr;
            }
            if (g_hPreviewBmp) {
                DeleteObject(g_hPreviewBmp);
                g_hPreviewBmp = nullptr;
            }
            if (g_hFont) {
                DeleteObject(g_hFont);
                g_hFont = nullptr;
            }
            PostQuitMessage(0);
            return 0;
        }
    }

    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

bool HandleShortcutKey(HWND hwnd, const MSG& msg) {
    if (msg.message == WM_KEYDOWN) {
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (msg.wParam == VK_DELETE) {
            SendMessageW(hwnd, WM_COMMAND, IDC_REMOVE, 0);
            return true;
        }
        if (ctrl && msg.wParam == 'O') {
            SendMessageW(hwnd, WM_COMMAND, IDC_ADD, 0);
            return true;
        }
        if (ctrl && msg.wParam == 'S') {
            SendMessageW(hwnd, WM_COMMAND, IDC_EXPORT, 0);
            return true;
        }
    } else if (msg.message == WM_SYSKEYDOWN) {
        if (msg.wParam == VK_UP) {
            SendMessageW(hwnd, WM_COMMAND, IDC_UP, 0);
            return true;
        }
        if (msg.wParam == VK_DOWN) {
            SendMessageW(hwnd, WM_COMMAND, IDC_DOWN, 0);
            return true;
        }
    }
    return false;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc > 1) {
        ComDropMode dropMode = ComDropMode::None;
        for (int i = 1; i < argc; ++i) {
            if (TigleI2P::StrEqI(argv[i], L"--com-drop-single")) dropMode = ComDropMode::SinglePdf;
            else if (TigleI2P::StrEqI(argv[i], L"--com-drop-compact")) dropMode = ComDropMode::Compact5Mb;
            else if (TigleI2P::StrEqI(argv[i], L"--com-drop-lossless")) dropMode = ComDropMode::LosslessPdf;
            else if (TigleI2P::StrEqI(argv[i], L"--com-drop-split")) dropMode = ComDropMode::SplitPdf;
            else if (TigleI2P::StrEqI(argv[i], L"--com-drop-gui")) dropMode = ComDropMode::OpenGui;
        }
        if (dropMode != ComDropMode::None) {
            LocalFree(argv);
            int dropRes = RunComDropServer(dropMode);
            if (dropRes >= 0) return dropRes;
        } else {
            int code = RunCli(argc, argv);
            LocalFree(argv);
            return code;
        }
    } else if (argv) {
        LocalFree(argv);
    }

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    WNDCLASSEXW pwc = { sizeof(pwc) };
    pwc.style = CS_DBLCLKS;
    pwc.lpfnWndProc = PreviewWndProc;
    pwc.hInstance = hInstance;
    pwc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    pwc.lpszClassName = PREVIEW_CLASS;
    RegisterClassExW(&pwc);

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_TIGLEI2P));
    wc.hIconSm = wc.hIcon;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = MAIN_CLASS;
    if (!RegisterClassExW(&wc)) return 1;

    int dpi = static_cast<int>(GetDpiForSystem());
    if (dpi <= 0) dpi = 96;
    RECT wr = { 0, 0, S(820, dpi), S(520, dpi) };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_CLIPCHILDREN;
    AdjustWindowRectEx(&wr, style, FALSE, 0);

    HWND hwnd = CreateWindowExW(0, MAIN_CLASS, L"TigleI2P — Image to PDF", style,
                                CW_USEDEFAULT, CW_USEDEFAULT, wr.right - wr.left, wr.bottom - wr.top,
                                nullptr, nullptr, hInstance, nullptr);
    if (!hwnd) return 1;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_MOUSEWHEEL && g_hPreview) {
            POINT pt = { static_cast<short>(LOWORD(msg.lParam)), static_cast<short>(HIWORD(msg.lParam)) };
            RECT prc = {};
            GetWindowRect(g_hPreview, &prc);
            if (PtInRect(&prc, pt)) {
                SendMessageW(g_hPreview, WM_MOUSEWHEEL, msg.wParam, msg.lParam);
                continue;
            }
        }
        if (HandleShortcutKey(hwnd, msg)) {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return static_cast<int>(msg.wParam);
}

extern "C" void WINAPI wWinMainCRTStartup() {
    int exitCode = wWinMain(GetModuleHandleW(nullptr), nullptr, nullptr, SW_SHOWDEFAULT);
    ExitProcess(static_cast<UINT>(exitCode));
}
