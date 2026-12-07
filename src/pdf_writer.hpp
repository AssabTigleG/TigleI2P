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

// Converts imagePaths[0..imageCount-1] into a multi-page PDF at outPdfPath.
// Each page is sized to fit its image dimensions (72 pt / 96 DPI).
// Returns the number of pages written, or 0 on failure.
int BuildPdfFromImages(const wchar_t* const* imagePaths, int imageCount,
                       const wchar_t* outPdfPath, QualityMode quality);

} // namespace TigleI2P
