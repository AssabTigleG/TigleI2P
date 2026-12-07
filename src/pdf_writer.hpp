#pragma once
#include <windows.h>

namespace TigleI2P {

enum class CompressionMode {
    Jpeg = 0,
    LosslessFlate = 1,
    JpegPassthrough = 2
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
    CompressionMode compression = CompressionMode::Jpeg;
    int jpegQuality = 85; // 1..100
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
