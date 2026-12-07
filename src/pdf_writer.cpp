#include "pdf_writer.hpp"
#include "strutil.hpp"
#include <gdiplus.h>

#pragma comment(lib, "kernel32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "ole32.lib")

namespace TigleI2P {

namespace {

using FnGdiplusStartup = Gdiplus::Status(WINAPI*)(ULONG_PTR*, const Gdiplus::GdiplusStartupInput*, Gdiplus::GdiplusStartupOutput*);
using FnGdiplusShutdown = void(WINAPI*)(ULONG_PTR);
using FnGdipGetImageEncodersSize = Gdiplus::GpStatus(WINGDIPAPI*)(UINT*, UINT*);
using FnGdipGetImageEncoders = Gdiplus::GpStatus(WINGDIPAPI*)(UINT, UINT, Gdiplus::ImageCodecInfo*);
using FnGdipLoadImageFromFile = Gdiplus::GpStatus(WINGDIPAPI*)(GDIPCONST WCHAR*, Gdiplus::GpImage**);
using FnGdipGetImageWidth = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpImage*, UINT*);
using FnGdipGetImageHeight = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpImage*, UINT*);
using FnGdipSaveImageToStream = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpImage*, IStream*, GDIPCONST CLSID*, GDIPCONST Gdiplus::EncoderParameters*);
using FnGdipBitmapLockBits = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpBitmap*, GDIPCONST Gdiplus::Rect*, UINT, Gdiplus::PixelFormat, Gdiplus::BitmapData*);
using FnGdipBitmapUnlockBits = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpBitmap*, Gdiplus::BitmapData*);
using FnGdipGetPropertyItemSize = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpImage*, PROPID, UINT*);
using FnGdipGetPropertyItem = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpImage*, PROPID, UINT, Gdiplus::PropertyItem*);
using FnGdipImageRotateFlip = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpImage*, Gdiplus::RotateFlipType);
using FnGdipGetImagePixelFormat = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpImage*, Gdiplus::PixelFormat*);
using FnGdipCreateBitmapFromScan0 = Gdiplus::GpStatus(WINGDIPAPI*)(INT, INT, INT, Gdiplus::PixelFormat, BYTE*, Gdiplus::GpBitmap**);
using FnGdipGetImageGraphicsContext = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpImage*, Gdiplus::GpGraphics**);
using FnGdipGraphicsClear = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpGraphics*, Gdiplus::ARGB);
using FnGdipDrawImageRectI = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpGraphics*, Gdiplus::GpImage*, INT, INT, INT, INT);
using FnGdipSetInterpolationMode = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpGraphics*, Gdiplus::InterpolationMode);
using FnGdipDeleteGraphics = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpGraphics*);
using FnGdipCreateFromHDC = Gdiplus::GpStatus(WINGDIPAPI*)(HDC, Gdiplus::GpGraphics**);
using FnGdipDisposeImage = Gdiplus::GpStatus(WINGDIPAPI*)(Gdiplus::GpImage*);

struct GdiPlusApi {
    HMODULE dll = nullptr;
    ULONG_PTR token = 0;
    FnGdiplusStartup startup = nullptr;
    FnGdiplusShutdown shutdown = nullptr;
    FnGdipGetImageEncodersSize getEncSize = nullptr;
    FnGdipGetImageEncoders getEncoders = nullptr;
    FnGdipLoadImageFromFile loadImage = nullptr;
    FnGdipGetImageWidth getWidth = nullptr;
    FnGdipGetImageHeight getHeight = nullptr;
    FnGdipSaveImageToStream saveToStream = nullptr;
    FnGdipBitmapLockBits lockBits = nullptr;
    FnGdipBitmapUnlockBits unlockBits = nullptr;
    FnGdipGetPropertyItemSize getPropSize = nullptr;
    FnGdipGetPropertyItem getProp = nullptr;
    FnGdipImageRotateFlip rotateFlip = nullptr;
    FnGdipGetImagePixelFormat getPixelFormat = nullptr;
    FnGdipCreateBitmapFromScan0 createBitmap = nullptr;
    FnGdipGetImageGraphicsContext getGraphics = nullptr;
    FnGdipGraphicsClear graphicsClear = nullptr;
    FnGdipDrawImageRectI drawImageRectI = nullptr;
    FnGdipSetInterpolationMode setInterp = nullptr;
    FnGdipDeleteGraphics deleteGraphics = nullptr;
    FnGdipCreateFromHDC createFromHdc = nullptr;
    FnGdipDisposeImage disposeImage = nullptr;
    CLSID jpegClsid = {};
    CLSID pngClsid = {};
    bool hasJpeg = false;
    bool hasPng = false;
};

int GetEncoderClsid(const GdiPlusApi& api, const WCHAR* mime, CLSID* pClsid) {
    UINT num = 0, size = 0;
    api.getEncSize(&num, &size);
    if (size == 0) return -1;

    auto* info = static_cast<Gdiplus::ImageCodecInfo*>(HeapAlloc(GetProcessHeap(), 0, size));
    if (!info) return -1;

    int res = -1;
    if (api.getEncoders(num, size, info) == Gdiplus::Ok) {
        for (UINT i = 0; i < num; ++i) {
            if (StrEq(info[i].MimeType, mime)) {
                *pClsid = info[i].Clsid;
                res = static_cast<int>(i);
                break;
            }
        }
    }
    HeapFree(GetProcessHeap(), 0, info);
    return res;
}

bool InitGdiPlus(GdiPlusApi* api) {
    api->dll = LoadLibraryW(L"gdiplus.dll");
    if (!api->dll) return false;

    api->startup      = reinterpret_cast<FnGdiplusStartup>(GetProcAddress(api->dll, "GdiplusStartup"));
    api->shutdown     = reinterpret_cast<FnGdiplusShutdown>(GetProcAddress(api->dll, "GdiplusShutdown"));
    api->getEncSize   = reinterpret_cast<FnGdipGetImageEncodersSize>(GetProcAddress(api->dll, "GdipGetImageEncodersSize"));
    api->getEncoders  = reinterpret_cast<FnGdipGetImageEncoders>(GetProcAddress(api->dll, "GdipGetImageEncoders"));
    api->loadImage    = reinterpret_cast<FnGdipLoadImageFromFile>(GetProcAddress(api->dll, "GdipLoadImageFromFile"));
    api->getWidth     = reinterpret_cast<FnGdipGetImageWidth>(GetProcAddress(api->dll, "GdipGetImageWidth"));
    api->getHeight    = reinterpret_cast<FnGdipGetImageHeight>(GetProcAddress(api->dll, "GdipGetImageHeight"));
    api->saveToStream = reinterpret_cast<FnGdipSaveImageToStream>(GetProcAddress(api->dll, "GdipSaveImageToStream"));
    api->lockBits     = reinterpret_cast<FnGdipBitmapLockBits>(GetProcAddress(api->dll, "GdipBitmapLockBits"));
    api->unlockBits   = reinterpret_cast<FnGdipBitmapUnlockBits>(GetProcAddress(api->dll, "GdipBitmapUnlockBits"));
    api->getPropSize    = reinterpret_cast<FnGdipGetPropertyItemSize>(GetProcAddress(api->dll, "GdipGetPropertyItemSize"));
    api->getProp        = reinterpret_cast<FnGdipGetPropertyItem>(GetProcAddress(api->dll, "GdipGetPropertyItem"));
    api->rotateFlip     = reinterpret_cast<FnGdipImageRotateFlip>(GetProcAddress(api->dll, "GdipImageRotateFlip"));
    api->getPixelFormat = reinterpret_cast<FnGdipGetImagePixelFormat>(GetProcAddress(api->dll, "GdipGetImagePixelFormat"));
    api->createBitmap   = reinterpret_cast<FnGdipCreateBitmapFromScan0>(GetProcAddress(api->dll, "GdipCreateBitmapFromScan0"));
    api->getGraphics    = reinterpret_cast<FnGdipGetImageGraphicsContext>(GetProcAddress(api->dll, "GdipGetImageGraphicsContext"));
    api->graphicsClear  = reinterpret_cast<FnGdipGraphicsClear>(GetProcAddress(api->dll, "GdipGraphicsClear"));
    api->drawImageRectI = reinterpret_cast<FnGdipDrawImageRectI>(GetProcAddress(api->dll, "GdipDrawImageRectI"));
    api->setInterp      = reinterpret_cast<FnGdipSetInterpolationMode>(GetProcAddress(api->dll, "GdipSetInterpolationMode"));
    api->deleteGraphics = reinterpret_cast<FnGdipDeleteGraphics>(GetProcAddress(api->dll, "GdipDeleteGraphics"));
    api->createFromHdc  = reinterpret_cast<FnGdipCreateFromHDC>(GetProcAddress(api->dll, "GdipCreateFromHDC"));
    api->disposeImage   = reinterpret_cast<FnGdipDisposeImage>(GetProcAddress(api->dll, "GdipDisposeImage"));

    if (!api->startup || !api->shutdown || !api->getEncSize || !api->getEncoders ||
        !api->loadImage || !api->getWidth || !api->getHeight || !api->saveToStream ||
        !api->lockBits || !api->unlockBits || !api->disposeImage) {
        FreeLibrary(api->dll);
        api->dll = nullptr;
        return false;
    }

    Gdiplus::GdiplusStartupInput input;
    if (api->startup(&api->token, &input, nullptr) != Gdiplus::Ok) {
        FreeLibrary(api->dll);
        api->dll = nullptr;
        return false;
    }

    api->hasJpeg = (GetEncoderClsid(*api, L"image/jpeg", &api->jpegClsid) >= 0);
    api->hasPng  = (GetEncoderClsid(*api, L"image/png", &api->pngClsid) >= 0);
    return true;
}

WORD ApplyExifOrientation(const GdiPlusApi& api, Gdiplus::GpImage* img) {
    if (!api.getPropSize || !api.getProp || !api.rotateFlip || !img) return 1;

    constexpr PROPID kOrientationTag = 0x0112;
    UINT size = 0;
    if (api.getPropSize(img, kOrientationTag, &size) != Gdiplus::Ok || size < sizeof(Gdiplus::PropertyItem)) {
        return 1;
    }

    auto* item = static_cast<Gdiplus::PropertyItem*>(HeapAlloc(GetProcessHeap(), 0, size));
    if (!item) return 1;

    WORD orient = 1;
    if (api.getProp(img, kOrientationTag, size, item) == Gdiplus::Ok && item->value && item->length >= 2) {
        orient = *static_cast<const WORD*>(item->value);
        static const Gdiplus::RotateFlipType kMap[9] = {
            Gdiplus::RotateNoneFlipNone,
            Gdiplus::RotateNoneFlipNone, // 1
            Gdiplus::RotateNoneFlipX,    // 2
            Gdiplus::Rotate180FlipNone,  // 3
            Gdiplus::RotateNoneFlipY,    // 4
            Gdiplus::Rotate90FlipX,      // 5
            Gdiplus::Rotate90FlipNone,   // 6
            Gdiplus::Rotate270FlipX,     // 7
            Gdiplus::Rotate270FlipNone   // 8
        };
        if (orient >= 2 && orient <= 8) {
            api.rotateFlip(img, kMap[orient]);
        }
    }

    HeapFree(GetProcessHeap(), 0, item);
    return orient;
}

Gdiplus::GpImage* DownscaleImageIfNeeded(const GdiPlusApi& api, Gdiplus::GpImage* img,
                                           UINT* ioW, UINT* ioH, int maxDim) {
    if (!img || maxDim <= 0 || !ioW || !ioH) return img;
    UINT w = *ioW;
    UINT h = *ioH;
    if (w <= static_cast<UINT>(maxDim) && h <= static_cast<UINT>(maxDim)) return img;
    if (!api.createBitmap || !api.getGraphics || !api.graphicsClear || !api.drawImageRectI || !api.deleteGraphics) {
        return img;
    }

    UINT dstW = w;
    UINT dstH = h;
    if (w >= h) {
        dstW = static_cast<UINT>(maxDim);
        dstH = static_cast<UINT>((static_cast<unsigned long long>(maxDim) * h + w / 2) / w);
    } else {
        dstH = static_cast<UINT>(maxDim);
        dstW = static_cast<UINT>((static_cast<unsigned long long>(maxDim) * w + h / 2) / h);
    }
    if (dstW < 1) dstW = 1;
    if (dstH < 1) dstH = 1;

    constexpr Gdiplus::PixelFormat kFormat24bppRGB = 0x00021808;
    Gdiplus::GpBitmap* scaled = nullptr;
    if (api.createBitmap(static_cast<INT>(dstW), static_cast<INT>(dstH), 0, kFormat24bppRGB, nullptr, &scaled) != Gdiplus::Ok || !scaled) {
        return img;
    }

    Gdiplus::GpGraphics* gfx = nullptr;
    if (api.getGraphics(scaled, &gfx) == Gdiplus::Ok && gfx) {
        api.graphicsClear(gfx, 0xFFFFFFFF);
        if (api.setInterp) {
            api.setInterp(gfx, Gdiplus::InterpolationModeHighQualityBicubic);
        }
        api.drawImageRectI(gfx, img, 0, 0, static_cast<INT>(dstW), static_cast<INT>(dstH));
        api.deleteGraphics(gfx);
        api.disposeImage(img);
        *ioW = dstW;
        *ioH = dstH;
        return scaled;
    }

    api.disposeImage(scaled);
    return img;
}

Gdiplus::GpImage* CompositeWhiteIfAlpha(const GdiPlusApi& api, Gdiplus::GpImage* img, UINT w, UINT h) {
    if (!img || w == 0 || h == 0 || !api.getPixelFormat || !api.createBitmap ||
        !api.getGraphics || !api.graphicsClear || !api.drawImageRectI || !api.deleteGraphics) {
        return img;
    }

    Gdiplus::PixelFormat fmt = 0;
    if (api.getPixelFormat(img, &fmt) != Gdiplus::Ok) return img;

    constexpr Gdiplus::PixelFormat kAlphaFlag = 0x00040000;
    constexpr Gdiplus::PixelFormat kFormat24bppRGB = 0x00021808;
    if ((fmt & kAlphaFlag) == 0) return img;

    Gdiplus::GpBitmap* opaque = nullptr;
    if (api.createBitmap(static_cast<INT>(w), static_cast<INT>(h), 0, kFormat24bppRGB, nullptr, &opaque) != Gdiplus::Ok || !opaque) {
        return img;
    }

    Gdiplus::GpGraphics* gfx = nullptr;
    if (api.getGraphics(opaque, &gfx) == Gdiplus::Ok && gfx) {
        api.graphicsClear(gfx, 0xFFFFFFFF);
        api.drawImageRectI(gfx, img, 0, 0, static_cast<INT>(w), static_cast<INT>(h));
        api.deleteGraphics(gfx);
        api.disposeImage(img);
        return opaque;
    }

    api.disposeImage(opaque);
    return img;
}

void ShutdownGdiPlus(GdiPlusApi* api) {
    if (api->token) {
        api->shutdown(api->token);
        api->token = 0;
    }
    if (api->dll) {
        FreeLibrary(api->dll);
        api->dll = nullptr;
    }
}

struct PdfStreamWriter {
    HANDLE hFile = INVALID_HANDLE_VALUE;
    unsigned long long offset = 0;
    bool ok = true;

    void WriteRaw(const void* data, DWORD len) {
        if (!ok || len == 0) return;
        const auto* ptr = static_cast<const BYTE*>(data);
        DWORD remaining = len;
        while (remaining > 0) {
            DWORD written = 0;
            if (!WriteFile(hFile, ptr, remaining, &written, nullptr) || written == 0) {
                ok = false;
                return;
            }
            ptr += written;
            remaining -= written;
            offset += written;
        }
    }

    void WriteStr(const char* s) {
        WriteRaw(s, static_cast<DWORD>(StrLenA(s)));
    }
};

bool EncodeImageJpeg(const GdiPlusApi& api, Gdiplus::GpImage* img, ULONG quality, BYTE** outBuf, DWORD* outLen) {
    if (!api.hasJpeg) return false;

    IStream* stream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) || !stream) {
        return false;
    }

    // EncoderQuality GUID: {1D5BE4B5-FA4A-452D-9CDD-5DB35105E7EB}
    static const GUID kEncoderQuality = { 0x1d5be4b5, 0xfa4a, 0x452d, { 0x9c, 0xdd, 0x5d, 0xb3, 0x51, 0x05, 0xe7, 0xeb } };
    Gdiplus::EncoderParameters params = {};
    params.Count = 1;
    params.Parameter[0].Guid = kEncoderQuality;
    params.Parameter[0].Type = Gdiplus::EncoderParameterValueTypeLong;
    params.Parameter[0].NumberOfValues = 1;
    params.Parameter[0].Value = &quality;

    bool encoded = (api.saveToStream(img, stream, &api.jpegClsid, &params) == Gdiplus::Ok);
    if (encoded) {
        HGLOBAL hMem = nullptr;
        if (SUCCEEDED(GetHGlobalFromStream(stream, &hMem)) && hMem) {
            SIZE_T sz = GlobalSize(hMem);
            void* locked = GlobalLock(hMem);
            if (locked && sz > 0 && sz <= 0x7FFFFFFFUL) {
                auto* copy = static_cast<BYTE*>(HeapAlloc(GetProcessHeap(), 0, sz));
                if (copy) {
                    memcpy(copy, locked, sz);
                    *outBuf = copy;
                    *outLen = static_cast<DWORD>(sz);
                } else {
                    encoded = false;
                }
            } else {
                encoded = false;
            }
            if (locked) GlobalUnlock(hMem);
        } else {
            encoded = false;
        }
    }

    stream->Release();
    return encoded;
}

bool EncodeImageLosslessFlate(const GdiPlusApi& api, Gdiplus::GpImage* img, UINT w, UINT h, BYTE** outBuf, DWORD* outLen) {
    if (!api.hasPng || !api.getPixelFormat || !api.createBitmap || !api.getGraphics ||
        !api.drawImageRectI || !api.deleteGraphics) {
        return false;
    }

    // Ensure 24bppRGB so GDI+ writes PNG colorType=2 (RGB), bitDepth=8, interlace=0
    constexpr Gdiplus::PixelFormat kFormat24bppRGB = 0x00021808;
    Gdiplus::PixelFormat fmt = 0;
    Gdiplus::GpImage* target = img;
    Gdiplus::GpBitmap* converted = nullptr;
    if (api.getPixelFormat(img, &fmt) != Gdiplus::Ok || fmt != kFormat24bppRGB) {
        if (api.createBitmap(static_cast<INT>(w), static_cast<INT>(h), 0, kFormat24bppRGB, nullptr, &converted) != Gdiplus::Ok || !converted) {
            return false;
        }
        Gdiplus::GpGraphics* gfx = nullptr;
        if (api.getGraphics(converted, &gfx) != Gdiplus::Ok || !gfx) {
            api.disposeImage(converted);
            return false;
        }
        api.graphicsClear(gfx, 0xFFFFFFFF);
        api.drawImageRectI(gfx, img, 0, 0, static_cast<INT>(w), static_cast<INT>(h));
        api.deleteGraphics(gfx);
        target = converted;
    }

    IStream* stream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) || !stream) {
        if (converted) api.disposeImage(converted);
        return false;
    }

    bool ok = false;
    if (api.saveToStream(target, stream, &api.pngClsid, nullptr) == Gdiplus::Ok) {
        HGLOBAL hMem = nullptr;
        if (SUCCEEDED(GetHGlobalFromStream(stream, &hMem)) && hMem) {
            SIZE_T sz = GlobalSize(hMem);
            const auto* png = static_cast<const BYTE*>(GlobalLock(hMem));
            if (png && sz > 33 && png[0] == 0x89 && png[1] == 'P' && png[2] == 'N' && png[3] == 'G') {
                // Verify IHDR: bitDepth==8 (offset 24), colorType==2 RGB (offset 25), interlace==0 (offset 28)
                if (png[24] == 8 && png[25] == 2 && png[28] == 0) {
                    auto readBE32 = [](const BYTE* p) -> DWORD {
                        return (static_cast<DWORD>(p[0]) << 24) | (static_cast<DWORD>(p[1]) << 16) |
                               (static_cast<DWORD>(p[2]) << 8)  | static_cast<DWORD>(p[3]);
                    };
                    // First pass: sum IDAT payload sizes
                    DWORD totalIdat = 0;
                    SIZE_T pos = 8;
                    while (pos + 12 <= sz) {
                        DWORD chunkLen = readBE32(png + pos);
                        if (pos + 12 + chunkLen > sz) break;
                        if (png[pos + 4] == 'I' && png[pos + 5] == 'D' &&
                            png[pos + 6] == 'A' && png[pos + 7] == 'T') {
                            totalIdat += chunkLen;
                        }
                        pos += 12 + chunkLen;
                    }
                    if (totalIdat > 0) {
                        auto* idatBuf = static_cast<BYTE*>(HeapAlloc(GetProcessHeap(), 0, totalIdat));
                        if (idatBuf) {
                            DWORD dstOff = 0;
                            pos = 8;
                            while (pos + 12 <= sz) {
                                DWORD chunkLen = readBE32(png + pos);
                                if (pos + 12 + chunkLen > sz) break;
                                if (png[pos + 4] == 'I' && png[pos + 5] == 'D' &&
                                    png[pos + 6] == 'A' && png[pos + 7] == 'T') {
                                    memcpy(idatBuf + dstOff, png + pos + 8, chunkLen);
                                    dstOff += chunkLen;
                                }
                                pos += 12 + chunkLen;
                            }
                            *outBuf = idatBuf;
                            *outLen = totalIdat;
                            ok = true;
                        }
                    }
                }
            }
            if (png) GlobalUnlock(hMem);
        }
    }

    stream->Release();
    if (converted) api.disposeImage(converted);
    return ok;
}

bool ReadRawJpegBytes(const wchar_t* path, BYTE** outBuf, DWORD* outLen) {
    if (!path) return false;
    const wchar_t* dot = StrFindLast(path, L'.');
    if (!dot || (!StrEqI(dot, L".jpg") && !StrEqI(dot, L".jpeg"))) {
        return false;
    }

    HANDLE hFile = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER li = {};
    if (!GetFileSizeEx(hFile, &li) || li.QuadPart < 4 || li.QuadPart > 0x7FFFFFFFLL) {
        CloseHandle(hFile);
        return false;
    }

    DWORD size = static_cast<DWORD>(li.QuadPart);
    auto* buf = static_cast<BYTE*>(HeapAlloc(GetProcessHeap(), 0, size));
    if (!buf) {
        CloseHandle(hFile);
        return false;
    }

    DWORD read = 0;
    BOOL ok = ReadFile(hFile, buf, size, &read, nullptr);
    CloseHandle(hFile);

    if (!ok || read != size || buf[0] != 0xFF || buf[1] != 0xD8) {
        HeapFree(GetProcessHeap(), 0, buf);
        return false;
    }

    *outBuf = buf;
    *outLen = size;
    return true;
}

bool EncodeImageAdaptive(const GdiPlusApi& api, Gdiplus::GpImage** ioImg, UINT* ioW, UINT* ioH,
                         ULONG baseQ, DWORD budgetBytes, BYTE** outBuf, DWORD* outLen) {
    BYTE* bestBuf = nullptr;
    DWORD bestLen = 0;

    auto tryCandidate = [&](Gdiplus::GpImage* im, ULONG q) -> bool {
        BYTE* b = nullptr;
        DWORD l = 0;
        if (!EncodeImageJpeg(api, im, q, &b, &l)) return false;
        if (!bestBuf || l < bestLen) {
            if (bestBuf) HeapFree(GetProcessHeap(), 0, bestBuf);
            bestBuf = b;
            bestLen = l;
        } else {
            HeapFree(GetProcessHeap(), 0, b);
        }
        return (bestLen <= budgetBytes);
    };

    if (tryCandidate(*ioImg, baseQ)) {
        *outBuf = bestBuf;
        *outLen = bestLen;
        return true;
    }

    ULONG midQ = (baseQ > 55) ? 55 : 40;
    if (midQ < baseQ && tryCandidate(*ioImg, midQ)) {
        *outBuf = bestBuf;
        *outLen = bestLen;
        return true;
    }

    // Still over budget: downscale to 75% (min 640px) and try Q=38
    UINT curMax = (*ioW > *ioH) ? *ioW : *ioH;
    int step1Dim = static_cast<int>((curMax * 3) / 4);
    if (step1Dim < 640 && curMax > 640) step1Dim = 640;
    if (step1Dim > 0 && static_cast<UINT>(step1Dim) < curMax) {
        *ioImg = DownscaleImageIfNeeded(api, *ioImg, ioW, ioH, step1Dim);
        if (tryCandidate(*ioImg, 38)) {
            *outBuf = bestBuf;
            *outLen = bestLen;
            return true;
        }
    }

    // Final pass: downscale further to 66% (min 480px) and Q=28
    curMax = (*ioW > *ioH) ? *ioW : *ioH;
    int step2Dim = static_cast<int>((curMax * 2) / 3);
    if (step2Dim < 480 && curMax > 480) step2Dim = 480;
    if (step2Dim > 0 && static_cast<UINT>(step2Dim) < curMax) {
        *ioImg = DownscaleImageIfNeeded(api, *ioImg, ioW, ioH, step2Dim);
    }
    tryCandidate(*ioImg, 28);

    *outBuf = bestBuf;
    *outLen = bestLen;
    return (bestBuf != nullptr && bestLen > 0);
}

bool ExtractRawRgb24(const GdiPlusApi& api, Gdiplus::GpImage* img, UINT w, UINT h, BYTE** outBuf, DWORD* outLen) {
    if (w == 0 || h == 0) return false;
    unsigned long long total = static_cast<unsigned long long>(w) * h * 3ULL;
    if (total > 0x7FFFFFFFUL) return false;

    Gdiplus::Rect rc(0, 0, static_cast<INT>(w), static_cast<INT>(h));
    Gdiplus::BitmapData bd = {};
    constexpr Gdiplus::PixelFormat kFormat24bppRGB = 0x00021808;
    if (api.lockBits(reinterpret_cast<Gdiplus::GpBitmap*>(img), &rc, Gdiplus::ImageLockModeRead, kFormat24bppRGB, &bd) != Gdiplus::Ok) {
        return false;
    }

    auto* rgb = static_cast<BYTE*>(HeapAlloc(GetProcessHeap(), 0, static_cast<SIZE_T>(total)));
    if (!rgb) {
        api.unlockBits(reinterpret_cast<Gdiplus::GpBitmap*>(img), &bd);
        return false;
    }

    const auto* srcBase = static_cast<const BYTE*>(bd.Scan0);
    for (UINT y = 0; y < h; ++y) {
        const BYTE* srcRow = srcBase + static_cast<size_t>(y) * static_cast<size_t>(bd.Stride);
        BYTE* dstRow = rgb + static_cast<size_t>(y) * w * 3;
        for (UINT x = 0; x < w; ++x) {
            // Convert GDI+ BGR24 -> PDF RGB24
            dstRow[x * 3 + 0] = srcRow[x * 3 + 2];
            dstRow[x * 3 + 1] = srcRow[x * 3 + 1];
            dstRow[x * 3 + 2] = srcRow[x * 3 + 0];
        }
    }

    api.unlockBits(reinterpret_cast<Gdiplus::GpBitmap*>(img), &bd);
    *outBuf = rgb;
    *outLen = static_cast<DWORD>(total);
    return true;
}

} // namespace

int BuildPdfFromImages(const wchar_t* const* imagePaths, int imageCount,
                       const wchar_t* outPdfPath, const PdfOptions& opts) {
    if (!imagePaths || imageCount <= 0 || !outPdfPath) return 0;
    const CompressionMode comp = opts.compression;
    const ULONG jpegQ = static_cast<ULONG>((opts.jpegQuality < 1) ? 1 : ((opts.jpegQuality > 100) ? 100 : opts.jpegQuality));

    GdiPlusApi api;
    if (!InitGdiPlus(&api)) return 0;

    HANDLE hFile = CreateFileW(outPdfPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        ShutdownGdiPlus(&api);
        return 0;
    }

    // Reserve object slots: 1=Catalog, 2=Pages, optional 3=Helvetica Font, then 3 objects per page, +1 Info
    const int maxObjects = 4 + imageCount * 3;
    auto* offsets = static_cast<unsigned long long*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (maxObjects + 1) * sizeof(unsigned long long)));
    auto* pageIds = static_cast<int*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, imageCount * sizeof(int)));
    if (!offsets || !pageIds) {
        if (offsets) HeapFree(GetProcessHeap(), 0, offsets);
        if (pageIds) HeapFree(GetProcessHeap(), 0, pageIds);
        CloseHandle(hFile);
        ShutdownGdiPlus(&api);
        return 0;
    }

    PdfStreamWriter w;
    w.hFile = hFile;
    w.WriteStr("%PDF-1.4\n%\xE2\xE3\xCF\xD3\n");

    int fontObj = 0;
    int nextObjId = 3;
    if (opts.pageNumbers) {
        fontObj = nextObjId++;
        offsets[fontObj] = w.offset;
        char fontBuf[128] = {};
        wsprintfA(fontBuf, "%d 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>\nendobj\n", fontObj);
        w.WriteStr(fontBuf);
    }

    int pagesWritten = 0;
    int firstWidthPt = 0;

    unsigned long long remainingBudget = 0;
    if (opts.targetSizeMb > 0) {
        unsigned long long targetBytes = static_cast<unsigned long long>(opts.targetSizeMb) * 1024ULL * 1024ULL;
        unsigned long long overhead = static_cast<unsigned long long>(imageCount) * 512ULL + 1024ULL;
        remainingBudget = (targetBytes > overhead) ? (targetBytes - overhead) : (targetBytes / 2);
    }

    for (int i = 0; i < imageCount && w.ok; ++i) {
        if (opts.progressFn) {
            opts.progressFn(i + 1, imageCount, opts.progressUserData);
        }

        Gdiplus::GpImage* img = nullptr;
        if (api.loadImage(imagePaths[i], &img) != Gdiplus::Ok || !img) {
            continue;
        }

        WORD orient = ApplyExifOrientation(api, img);

        UINT imgW = 0, imgH = 0;
        api.getWidth(img, &imgW);
        api.getHeight(img, &imgH);

        Gdiplus::PixelFormat origFmt = 0;
        if (api.getPixelFormat) {
            api.getPixelFormat(img, &origFmt);
        }

        BYTE* imgBytes = nullptr;
        DWORD imgLen = 0;
        bool isJpeg = false;
        bool isFlate = false;

        constexpr Gdiplus::PixelFormat kFormat24bppRGB = 0x00021808;
        bool needDownscale = (opts.maxDimPx > 0 && (imgW > static_cast<UINT>(opts.maxDimPx) || imgH > static_cast<UINT>(opts.maxDimPx)));
        if (imgW > 0 && imgH > 0 && !needDownscale && comp == CompressionMode::JpegPassthrough &&
            orient == 1 && origFmt == kFormat24bppRGB &&
            ReadRawJpegBytes(imagePaths[i], &imgBytes, &imgLen)) {
            isJpeg = true;
        } else if (imgW > 0 && imgH > 0) {
            img = CompositeWhiteIfAlpha(api, img, imgW, imgH);
            if (needDownscale) {
                img = DownscaleImageIfNeeded(api, img, &imgW, &imgH, opts.maxDimPx);
            }
            if (opts.targetSizeMb > 0 && comp == CompressionMode::Jpeg) {
                int remPages = imageCount - i;
                if (remPages < 1) remPages = 1;
                DWORD pageBudget = static_cast<DWORD>(remainingBudget / static_cast<unsigned long long>(remPages));
                if (pageBudget < 4096) pageBudget = 4096;
                isJpeg = EncodeImageAdaptive(api, &img, &imgW, &imgH, jpegQ, pageBudget, &imgBytes, &imgLen);
                if (isJpeg) {
                    remainingBudget = (remainingBudget > imgLen) ? (remainingBudget - imgLen) : 0;
                }
            } else if (comp == CompressionMode::LosslessFlate) {
                if (EncodeImageLosslessFlate(api, img, imgW, imgH, &imgBytes, &imgLen)) {
                    isFlate = true;
                } else if (!ExtractRawRgb24(api, img, imgW, imgH, &imgBytes, &imgLen)) {
                    isJpeg = EncodeImageJpeg(api, img, 100, &imgBytes, &imgLen);
                }
            } else {
                isJpeg = EncodeImageJpeg(api, img, jpegQ, &imgBytes, &imgLen);
            }
        }

        api.disposeImage(img);
        if (!imgBytes || imgLen == 0) {
            if (imgBytes) HeapFree(GetProcessHeap(), 0, imgBytes);
            continue;
        }

        int dpi = (opts.targetDpi > 0) ? opts.targetDpi : 96;
        int imgPtW = MulDiv(static_cast<int>(imgW), 72, dpi);
        int imgPtH = MulDiv(static_cast<int>(imgH), 72, dpi);
        if (imgPtW < 1) imgPtW = 1;
        if (imgPtH < 1) imgPtH = 1;

        if (opts.uniformWidth && opts.pageSize == PageSizePreset::FitImage) {
            if (firstWidthPt == 0) {
                firstWidthPt = imgPtW;
            } else {
                imgPtW = firstWidthPt;
                imgPtH = static_cast<int>((static_cast<unsigned long long>(firstWidthPt) * imgH + imgW / 2) / imgW);
                if (imgPtH < 1) imgPtH = 1;
            }
        }

        int margin = (opts.marginPt >= 0 && opts.marginPt <= 144) ? opts.marginPt : 0;
        int pageW = imgPtW + margin * 2;
        int pageH = imgPtH + margin * 2;
        int drawX = margin;
        int drawY = margin;
        int drawW = imgPtW;
        int drawH = imgPtH;

        if (opts.pageSize != PageSizePreset::FitImage) {
            int baseW = (opts.pageSize == PageSizePreset::A4) ? 595 : 612;
            int baseH = (opts.pageSize == PageSizePreset::A4) ? 842 : 792;
            bool landscape = (opts.orientation == OrientationMode::Landscape) ||
                             (opts.orientation == OrientationMode::Auto && imgW > imgH);
            pageW = landscape ? baseH : baseW;
            pageH = landscape ? baseW : baseH;

            int availW = pageW - margin * 2;
            int availH = pageH - margin * 2;
            if (availW < 1) availW = 1;
            if (availH < 1) availH = 1;

            // Fit proportionally inside availW x availH
            if (static_cast<unsigned long long>(imgW) * availH >= static_cast<unsigned long long>(availW) * imgH) {
                drawW = availW;
                drawH = static_cast<int>((static_cast<unsigned long long>(availW) * imgH + imgW / 2) / imgW);
            } else {
                drawH = availH;
                drawW = static_cast<int>((static_cast<unsigned long long>(availH) * imgW + imgH / 2) / imgH);
            }
            if (drawW < 1) drawW = 1;
            if (drawH < 1) drawH = 1;
            drawX = (pageW - drawW) / 2;
            drawY = (pageH - drawH) / 2;
        }

        int pageObj = nextObjId++;
        int contentObj = nextObjId++;
        int imageObj = nextObjId++;
        pageIds[pagesWritten++] = pageObj;

        char buf[512] = {};

        // Page object
        offsets[pageObj] = w.offset;
        if (opts.pageNumbers && fontObj > 0) {
            wsprintfA(buf,
                      "%d 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %d %d] "
                      "/Resources << /XObject << /Im0 %d 0 R >> /Font << /F1 %d 0 R >> >> /Contents %d 0 R >>\nendobj\n",
                      pageObj, pageW, pageH, imageObj, fontObj, contentObj);
        } else {
            wsprintfA(buf,
                      "%d 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %d %d] "
                      "/Resources << /XObject << /Im0 %d 0 R >> >> /Contents %d 0 R >>\nendobj\n",
                      pageObj, pageW, pageH, imageObj, contentObj);
        }
        w.WriteStr(buf);

        // Content stream object
        char contentStream[256] = {};
        if (opts.pageNumbers) {
            int numX = (pageW > 64) ? (pageW - 52) : 6;
            wsprintfA(contentStream,
                      "q\n%d 0 0 %d %d %d cm\n/Im0 Do\nQ\nBT\n/F1 10 Tf\n0.35 0.35 0.35 rg\n%d 6 Td\n(%d / %d) Tj\nET\n",
                      drawW, drawH, drawX, drawY, numX, pagesWritten, imageCount);
        } else {
            wsprintfA(contentStream, "q\n%d 0 0 %d %d %d cm\n/Im0 Do\nQ\n", drawW, drawH, drawX, drawY);
        }
        DWORD contentLen = static_cast<DWORD>(StrLenA(contentStream));

        offsets[contentObj] = w.offset;
        wsprintfA(buf, "%d 0 obj\n<< /Length %lu >>\nstream\n", contentObj, contentLen);
        w.WriteStr(buf);
        w.WriteRaw(contentStream, contentLen);
        w.WriteStr("endstream\nendobj\n");

        // Image XObject
        offsets[imageObj] = w.offset;
        if (isFlate) {
            wsprintfA(buf,
                      "%d 0 obj\n<< /Type /XObject /Subtype /Image /Width %u /Height %u "
                      "/ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /FlateDecode "
                      "/DecodeParms << /Predictor 15 /Colors 3 /BitsPerComponent 8 /Columns %u >> "
                      "/Length %lu >>\nstream\n",
                      imageObj, imgW, imgH, imgW, imgLen);
        } else {
            wsprintfA(buf,
                      "%d 0 obj\n<< /Type /XObject /Subtype /Image /Width %u /Height %u "
                      "/ColorSpace /DeviceRGB /BitsPerComponent 8 %s/Length %lu >>\nstream\n",
                      imageObj, imgW, imgH, isJpeg ? "/Filter /DCTDecode " : "", imgLen);
        }
        w.WriteStr(buf);
        w.WriteRaw(imgBytes, imgLen);
        w.WriteStr("\nendstream\nendobj\n");

        HeapFree(GetProcessHeap(), 0, imgBytes);
    }

    if (w.ok && pagesWritten > 0) {
        // Object 1: Catalog
        offsets[1] = w.offset;
        w.WriteStr("1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");

        // Object 2: Pages
        offsets[2] = w.offset;
        w.WriteStr("2 0 obj\n<< /Type /Pages /Kids [");
        for (int i = 0; i < pagesWritten; ++i) {
            char ref[32] = {};
            wsprintfA(ref, "%s%d 0 R", (i > 0) ? " " : "", pageIds[i]);
            w.WriteStr(ref);
        }
        char countBuf[64] = {};
        wsprintfA(countBuf, "] /Count %d >>\nendobj\n", pagesWritten);
        w.WriteStr(countBuf);

        // Info metadata object
        int infoObj = nextObjId++;
        offsets[infoObj] = w.offset;

        const wchar_t* base = StrFindLast(outPdfPath, L'\\');
        base = base ? (base + 1) : outPdfPath;
        char titleUtf8[256] = {};
        WideCharToMultiByte(CP_UTF8, 0, base, -1, titleUtf8, sizeof(titleUtf8) - 1, nullptr, nullptr);
        char safeTitle[320] = {};
        int tj = 0;
        for (int ti = 0; titleUtf8[ti] != '\0' && tj + 2 < static_cast<int>(sizeof(safeTitle)); ++ti) {
            char c = titleUtf8[ti];
            if (c == '(' || c == ')' || c == '\\') {
                safeTitle[tj++] = '\\';
            }
            safeTitle[tj++] = c;
        }
        safeTitle[tj] = '\0';

        SYSTEMTIME st = {};
        GetLocalTime(&st);
        char infoBuf[512] = {};
        wsprintfA(infoBuf,
                  "%d 0 obj\n<< /Title (%s) /Creator (TigleI2P) /CreationDate (D:%04d%02d%02d%02d%02d%02d) >>\nendobj\n",
                  infoObj, safeTitle, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        w.WriteStr(infoBuf);

        // Cross-reference table
        unsigned long long xrefOffset = w.offset;
        char hdr[64] = {};
        wsprintfA(hdr, "xref\n0 %d\n0000000000 65535 f \n", nextObjId);
        w.WriteStr(hdr);

        for (int id = 1; id < nextObjId; ++id) {
            char entry[32] = {};
            wsprintfA(entry, "%010I64u 00000 n \n", offsets[id]);
            w.WriteStr(entry);
        }

        char trailer[160] = {};
        wsprintfA(trailer, "trailer\n<< /Size %d /Root 1 0 R /Info %d 0 R >>\nstartxref\n%I64u\n%%%%EOF\n",
                  nextObjId, infoObj, xrefOffset);
        w.WriteStr(trailer);
    }

    HeapFree(GetProcessHeap(), 0, pageIds);
    HeapFree(GetProcessHeap(), 0, offsets);
    CloseHandle(hFile);
    ShutdownGdiPlus(&api);

    if (!w.ok || pagesWritten == 0) {
        DeleteFileW(outPdfPath);
        return 0;
    }
    return pagesWritten;
}

HBITMAP CreatePreviewBitmap(const wchar_t* imagePath, int maxDim, int* outW, int* outH) {
    if (!imagePath || maxDim <= 0) return nullptr;

    GdiPlusApi api;
    if (!InitGdiPlus(&api) || !api.createFromHdc || !api.drawImageRectI || !api.deleteGraphics) {
        ShutdownGdiPlus(&api);
        return nullptr;
    }

    Gdiplus::GpImage* img = nullptr;
    if (api.loadImage(imagePath, &img) != Gdiplus::Ok || !img) {
        ShutdownGdiPlus(&api);
        return nullptr;
    }

    ApplyExifOrientation(api, img);
    UINT imgW = 0, imgH = 0;
    api.getWidth(img, &imgW);
    api.getHeight(img, &imgH);

    HBITMAP hbm = nullptr;
    if (imgW > 0 && imgH > 0) {
        int dstW = static_cast<int>(imgW);
        int dstH = static_cast<int>(imgH);
        if (dstW > maxDim || dstH > maxDim) {
            if (dstW >= dstH) {
                dstH = static_cast<int>((static_cast<unsigned long long>(maxDim) * imgH + imgW / 2) / imgW);
                dstW = maxDim;
            } else {
                dstW = static_cast<int>((static_cast<unsigned long long>(maxDim) * imgW + imgH / 2) / imgH);
                dstH = maxDim;
            }
            if (dstW < 1) dstW = 1;
            if (dstH < 1) dstH = 1;
        }

        HDC hdcScreen = GetDC(nullptr);
        if (hdcScreen) {
            HDC hdcMem = CreateCompatibleDC(hdcScreen);
            hbm = CreateCompatibleBitmap(hdcScreen, dstW, dstH);
            if (hdcMem && hbm) {
                HGDIOBJ oldBm = SelectObject(hdcMem, hbm);
                RECT rc = { 0, 0, dstW, dstH };
                FillRect(hdcMem, &rc, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));

                Gdiplus::GpGraphics* gfx = nullptr;
                if (api.createFromHdc(hdcMem, &gfx) == Gdiplus::Ok && gfx) {
                    api.drawImageRectI(gfx, img, 0, 0, dstW, dstH);
                    api.deleteGraphics(gfx);
                }
                SelectObject(hdcMem, oldBm);
                if (outW) *outW = dstW;
                if (outH) *outH = dstH;
            }
            if (hdcMem) DeleteDC(hdcMem);
            ReleaseDC(nullptr, hdcScreen);
        }
    }

    api.disposeImage(img);
    ShutdownGdiPlus(&api);
    return hbm;
}

} // namespace TigleI2P
