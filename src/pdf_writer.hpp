#pragma once
#include <windows.h>

namespace TigleI2P {

enum class QualityMode {
    Jpeg50 = 50,
    Jpeg75 = 75,
    Jpeg85 = 85,
    Jpeg100 = 100,
    LosslessRgb = 0,
    JpegPassthrough = 1
};

enum class PageSizePreset {
    FitImage = 0,
    A4 = 1,
    Letter = 2
};

enum class OrientationMode {
    Auto = 0,
    Portrait = 1,
    Landscape = 2
};

using PdfProgressFn = void(*)(int current, int total, void* userData);

struct PdfOptions {
    QualityMode quality = QualityMode::Jpeg85;
    PageSizePreset pageSize = PageSizePreset::FitImage;
    OrientationMode orientation = OrientationMode::Auto;
    int marginPt = 0;
    int targetDpi = 96;
    bool uniformWidth = false;
    bool pageNumbers = false;
    PdfProgressFn progressFn = nullptr;
    void* progressUserData = nullptr;
};

// Converts imagePaths[0..imageCount-1] into a multi-page PDF at outPdfPath.
// Returns the number of pages written, or 0 on failure.
int BuildPdfFromImages(const wchar_t* const* imagePaths, int imageCount,
                       const wchar_t* outPdfPath, const PdfOptions& opts);

// Renders a scaled thumbnail HBITMAP (caller owns via DeleteObject) with bgColor background.
HBITMAP CreateThumbnailBitmap(const wchar_t* imagePath, int boxW, int boxH, COLORREF bgColor);

} // namespace TigleI2P
