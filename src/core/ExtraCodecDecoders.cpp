#include "ExtraCodecDecoders.h"
#include <fstream>
#include <vector>
#include <cstring>
#include <algorithm>

#if !defined(_DEBUG)
#define LIBHEIF_STATIC_BUILD
#define LIBDE265_STATIC_BUILD
#define JXL_STATIC_DEFINE

#include <webp/decode.h>
#include <webp/demux.h>
#include <libheif/heif.h>
#include <jxl/decode.h>
#include <jxl/thread_parallel_runner.h>
#endif

static HBITMAP Create32bppDIBFromBuffer(UINT width, UINT height, void** ppBits) {
    if (width == 0 || height == 0 || width > 32767 || height > 32767) return nullptr;
    if ((size_t)width * height > 268435456ULL) return nullptr;

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = (LONG)width;
    bmi.bmiHeader.biHeight = -(LONG)height;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC hdcScreen = GetDC(nullptr);
    HBITMAP hBmp = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, ppBits, nullptr, 0);
    ReleaseDC(nullptr, hdcScreen);
    return hBmp;
}

static bool CheckBufferHasAlpha(const uint32_t* p, UINT width, UINT height) {
    size_t count = (size_t)width * height;
    for (size_t i = 0; i < count; ++i) {
        if ((uint8_t)(p[i] >> 24) < 255) return true;
    }
    return false;
}

static uint32_t PremultiplyRGBAtoBGRA(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (a == 255) {
        return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    }
    if (a == 0) return 0;
    uint32_t pr = ((uint32_t)r * a + 127) / 255;
    uint32_t pg = ((uint32_t)g * a + 127) / 255;
    uint32_t pb = ((uint32_t)b * a + 127) / 255;
    return ((uint32_t)a << 24) | (pr << 16) | (pg << 8) | pb;
}

bool ExtraCodecDecoders::CanHandleExtension(const std::wstring& path) {
    LPCWSTR ext = PathFindExtensionW(path.c_str());
    if (!ext || *ext == L'\0') return false;

    return (_wcsicmp(ext, L".webp") == 0 ||
            _wcsicmp(ext, L".heic") == 0 ||
            _wcsicmp(ext, L".heif") == 0 ||
            _wcsicmp(ext, L".avif") == 0 ||
            _wcsicmp(ext, L".jxl") == 0);
}

#if !defined(_DEBUG)
static std::shared_ptr<LoadedImage> DecodeWebP(const uint8_t* data, size_t size, const std::wstring& displayPath) {
    WebPData webpData = { data, size };
    WebPAnimDecoderOptions decOpts;
    if (!WebPAnimDecoderOptionsInit(&decOpts)) return nullptr;
    decOpts.color_mode = MODE_bgrA; // GDI 호환 Premultiplied BGRA
    decOpts.use_threads = 1;

    WebPAnimDecoder* dec = WebPAnimDecoderNew(&webpData, &decOpts);
    if (!dec) {
        // 단일 프레임 Fallback
        int w = 0, h = 0;
        if (!WebPGetInfo(data, size, &w, &h) || w <= 0 || h <= 0) return nullptr;

        void* pBits = nullptr;
        HBITMAP hBmp = Create32bppDIBFromBuffer((UINT)w, (UINT)h, &pBits);
        if (!hBmp || !pBits) return nullptr;

        uint8_t* decoded = WebPDecodeBGRAInto(data, size, (uint8_t*)pBits, (size_t)w * h * 4, w * 4);
        if (!decoded) {
            DeleteObject(hBmp);
            return nullptr;
        }

        uint32_t* px = (uint32_t*)pBits;
        bool hasAlpha = CheckBufferHasAlpha(px, (UINT)w, (UINT)h);
        if (hasAlpha) {
            size_t total = (size_t)w * h;
            for (size_t i = 0; i < total; ++i) {
                uint32_t c = px[i];
                uint8_t a = (uint8_t)(c >> 24);
                if (a < 255) {
                    px[i] = PremultiplyRGBAtoBGRA((uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c, a);
                }
            }
        }

        auto loaded = std::make_shared<LoadedImage>();
        loaded->filePath = displayPath;
        loaded->fileSize = size;
        loaded->fileType = L".WEBP";
        loaded->totalWidth = (UINT)w;
        loaded->totalHeight = (UINT)h;
        loaded->isAnimated = false;

        ImageFrame f;
        f.hBitmap = hBmp;
        f.width = (UINT)w;
        f.height = (UINT)h;
        f.delayMs = 100;
        f.hasAlpha = hasAlpha;
        loaded->frames.push_back(f);
        return loaded;
    }

    WebPAnimInfo animInfo = {};
    if (!WebPAnimDecoderGetInfo(dec, &animInfo) || animInfo.canvas_width == 0 || animInfo.canvas_height == 0) {
        WebPAnimDecoderDelete(dec);
        return nullptr;
    }

    UINT canvasW = animInfo.canvas_width;
    UINT canvasH = animInfo.canvas_height;

    size_t bytesPerFrame = (size_t)canvasW * canvasH * 4;
    size_t maxFramesBudget = 300;
    if (bytesPerFrame > 0) {
        maxFramesBudget = (512ULL * 1024ULL * 1024ULL) / bytesPerFrame;
        if (maxFramesBudget < 20) maxFramesBudget = 20;
        if (maxFramesBudget > 500) maxFramesBudget = 500;
    }

    auto loaded = std::make_shared<LoadedImage>();
    loaded->filePath = displayPath;
    loaded->fileSize = size;
    loaded->fileType = L".WEBP";
    loaded->totalWidth = canvasW;
    loaded->totalHeight = canvasH;
    loaded->isAnimated = (animInfo.frame_count > 1);

    int prevTimestamp = 0;
    UINT loadedCount = 0;
    while (WebPAnimDecoderHasMoreFrames(dec) && loadedCount < maxFramesBudget) {
        uint8_t* frameBuf = nullptr;
        int timestamp = 0;
        if (!WebPAnimDecoderGetNext(dec, &frameBuf, &timestamp) || !frameBuf) break;

        void* pBits = nullptr;
        HBITMAP hBmp = Create32bppDIBFromBuffer(canvasW, canvasH, &pBits);
        if (!hBmp || !pBits) break;

        memcpy(pBits, frameBuf, (size_t)canvasW * canvasH * 4);

        ImageFrame f;
        f.hBitmap = hBmp;
        f.width = canvasW;
        f.height = canvasH;
        int dur = timestamp - prevTimestamp;
        f.delayMs = (dur >= 20) ? (UINT)dur : 100;
        f.hasAlpha = CheckBufferHasAlpha((const uint32_t*)pBits, canvasW, canvasH);
        loaded->frames.push_back(f);

        prevTimestamp = timestamp;
        loadedCount++;
    }

    WebPAnimDecoderDelete(dec);

    if (loaded->frames.empty()) return nullptr;
    if (loaded->frames.size() <= 1) loaded->isAnimated = false;
    return loaded;
}

static std::shared_ptr<LoadedImage> DecodeHeifOrAvif(const uint8_t* data, size_t size, const std::wstring& displayPath, bool autoRotate) {
    heif_context* ctx = heif_context_alloc();
    if (!ctx) return nullptr;

    struct heif_error err = heif_context_read_from_memory_without_copy(ctx, data, size, nullptr);
    if (err.code != heif_error_Ok) {
        heif_context_free(ctx);
        return nullptr;
    }

    heif_image_handle* handle = nullptr;
    err = heif_context_get_primary_image_handle(ctx, &handle);
    if (err.code != heif_error_Ok || !handle) {
        heif_context_free(ctx);
        return nullptr;
    }

    bool hasAlpha = (heif_image_handle_has_alpha_channel(handle) != 0);
    heif_decoding_options* opts = heif_decoding_options_alloc();
    if (opts) {
        opts->ignore_transformations = autoRotate ? 0 : 1;
        opts->convert_hdr_to_8bit = 1;
    }

    heif_image* img = nullptr;
    err = heif_decode_image(handle, &img, heif_colorspace_RGB,
        hasAlpha ? heif_chroma_interleaved_RGBA : heif_chroma_interleaved_RGB, opts);
    if (opts) heif_decoding_options_free(opts);

    if (err.code != heif_error_Ok || !img) {
        heif_image_handle_release(handle);
        heif_context_free(ctx);
        return nullptr;
    }

    int w = heif_image_get_primary_width(img);
    int h = heif_image_get_primary_height(img);
    int srcStride = 0;
    const uint8_t* srcPlane = heif_image_get_plane_readonly(img, heif_channel_interleaved, &srcStride);

    if (w <= 0 || h <= 0 || !srcPlane) {
        heif_image_release(img);
        heif_image_handle_release(handle);
        heif_context_free(ctx);
        return nullptr;
    }

    void* pBits = nullptr;
    HBITMAP hBmp = Create32bppDIBFromBuffer((UINT)w, (UINT)h, &pBits);
    if (!hBmp || !pBits) {
        heif_image_release(img);
        heif_image_handle_release(handle);
        heif_context_free(ctx);
        return nullptr;
    }

    uint32_t* pDest = (uint32_t*)pBits;
    int bpp = hasAlpha ? 4 : 3;
    for (int y = 0; y < h; ++y) {
        const uint8_t* row = srcPlane + (size_t)y * srcStride;
        for (int x = 0; x < w; ++x) {
            uint8_t r = row[x * bpp + 0];
            uint8_t g = row[x * bpp + 1];
            uint8_t b = row[x * bpp + 2];
            uint8_t a = hasAlpha ? row[x * bpp + 3] : 255;
            pDest[(size_t)y * w + x] = PremultiplyRGBAtoBGRA(r, g, b, a);
        }
    }

    heif_image_release(img);
    heif_image_handle_release(handle);
    heif_context_free(ctx);

    auto loaded = std::make_shared<LoadedImage>();
    loaded->filePath = displayPath;
    loaded->fileSize = size;
    LPCWSTR ext = PathFindExtensionW(displayPath.c_str());
    if (ext) {
        loaded->fileType = ext;
        std::transform(loaded->fileType.begin(), loaded->fileType.end(), loaded->fileType.begin(), ::towupper);
    }
    loaded->totalWidth = (UINT)w;
    loaded->totalHeight = (UINT)h;
    loaded->isAnimated = false;

    ImageFrame f;
    f.hBitmap = hBmp;
    f.width = (UINT)w;
    f.height = (UINT)h;
    f.delayMs = 100;
    f.hasAlpha = hasAlpha ? CheckBufferHasAlpha(pDest, (UINT)w, (UINT)h) : false;
    loaded->frames.push_back(f);
    return loaded;
}

static std::shared_ptr<LoadedImage> DecodeJxl(const uint8_t* data, size_t size, const std::wstring& displayPath, bool autoRotate) {
    JxlDecoder* dec = JxlDecoderCreate(nullptr);
    if (!dec) return nullptr;

    void* runner = JxlThreadParallelRunnerCreate(nullptr, JxlThreadParallelRunnerDefaultNumWorkerThreads());
    if (runner) {
        JxlDecoderSetParallelRunner(dec, JxlThreadParallelRunner, runner);
    }

    JxlDecoderSetKeepOrientation(dec, autoRotate ? JXL_FALSE : JXL_TRUE);

    if (JxlDecoderSubscribeEvents(dec, JXL_DEC_BASIC_INFO | JXL_DEC_FRAME | JXL_DEC_FULL_IMAGE) != JXL_DEC_SUCCESS) {
        if (runner) JxlThreadParallelRunnerDestroy(runner);
        JxlDecoderDestroy(dec);
        return nullptr;
    }

    JxlDecoderSetInput(dec, data, size);
    JxlDecoderCloseInput(dec);

    JxlBasicInfo info = {};
    JxlFrameHeader frameHdr = {};
    JxlPixelFormat format = { 4, JXL_TYPE_UINT8, JXL_NATIVE_ENDIAN, 0 };
    std::vector<uint8_t> rgbaBuf;

    auto loaded = std::make_shared<LoadedImage>();
    loaded->filePath = displayPath;
    loaded->fileSize = size;
    loaded->fileType = L".JXL";

    for (;;) {
        JxlDecoderStatus status = JxlDecoderProcessInput(dec);
        if (status == JXL_DEC_ERROR || status == JXL_DEC_NEED_MORE_INPUT) {
            break;
        } else if (status == JXL_DEC_BASIC_INFO) {
            if (JxlDecoderGetBasicInfo(dec, &info) != JXL_DEC_SUCCESS || info.xsize == 0 || info.ysize == 0) {
                break;
            }
            loaded->totalWidth = info.xsize;
            loaded->totalHeight = info.ysize;
            loaded->isAnimated = (info.have_animation == JXL_TRUE);
        } else if (status == JXL_DEC_FRAME) {
            JxlDecoderGetFrameHeader(dec, &frameHdr);
        } else if (status == JXL_DEC_NEED_IMAGE_OUT_BUFFER) {
            size_t bufSize = 0;
            if (JxlDecoderImageOutBufferSize(dec, &format, &bufSize) != JXL_DEC_SUCCESS) break;
            rgbaBuf.resize(bufSize);
            if (JxlDecoderSetImageOutBuffer(dec, &format, rgbaBuf.data(), rgbaBuf.size()) != JXL_DEC_SUCCESS) break;
        } else if (status == JXL_DEC_FULL_IMAGE) {
            UINT w = info.xsize;
            UINT h = info.ysize;
            if (w == 0 || h == 0 || rgbaBuf.size() < (size_t)w * h * 4) break;

            void* pBits = nullptr;
            HBITMAP hBmp = Create32bppDIBFromBuffer(w, h, &pBits);
            if (!hBmp || !pBits) break;

            uint32_t* pDest = (uint32_t*)pBits;
            size_t total = (size_t)w * h;
            for (size_t i = 0; i < total; ++i) {
                uint8_t r = rgbaBuf[i * 4 + 0];
                uint8_t g = rgbaBuf[i * 4 + 1];
                uint8_t b = rgbaBuf[i * 4 + 2];
                uint8_t a = (info.alpha_bits > 0) ? rgbaBuf[i * 4 + 3] : 255;
                pDest[i] = PremultiplyRGBAtoBGRA(r, g, b, a);
            }

            ImageFrame f;
            f.hBitmap = hBmp;
            f.width = w;
            f.height = h;
            if (info.have_animation && info.animation.tps_numerator > 0) {
                double ms = (double)frameHdr.duration * 1000.0 * info.animation.tps_denominator / info.animation.tps_numerator;
                f.delayMs = (ms >= 20.0) ? (UINT)ms : 100;
            } else {
                f.delayMs = 100;
            }
            f.hasAlpha = (info.alpha_bits > 0) && CheckBufferHasAlpha(pDest, w, h);
            loaded->frames.push_back(f);

            if (!info.have_animation || loaded->frames.size() >= 300) {
                break;
            }
        } else if (status == JXL_DEC_SUCCESS) {
            break;
        }
    }

    if (runner) JxlThreadParallelRunnerDestroy(runner);
    JxlDecoderDestroy(dec);

    if (loaded->frames.empty()) return nullptr;
    if (loaded->frames.size() <= 1) loaded->isAnimated = false;
    return loaded;
}
#endif

std::shared_ptr<LoadedImage> ExtraCodecDecoders::DecodeMemory(const uint8_t* pData, size_t size, const std::wstring& displayPath, bool autoRotate) {
#if !defined(_DEBUG)
    if (!pData || size == 0) return nullptr;
    LPCWSTR ext = PathFindExtensionW(displayPath.c_str());
    if (!ext || *ext == L'\0') return nullptr;

    if (_wcsicmp(ext, L".webp") == 0) {
        return DecodeWebP(pData, size, displayPath);
    } else if (_wcsicmp(ext, L".heic") == 0 || _wcsicmp(ext, L".heif") == 0 || _wcsicmp(ext, L".avif") == 0) {
        return DecodeHeifOrAvif(pData, size, displayPath, autoRotate);
    } else if (_wcsicmp(ext, L".jxl") == 0) {
        return DecodeJxl(pData, size, displayPath, autoRotate);
    }
#else
    UNREFERENCED_PARAMETER(pData);
    UNREFERENCED_PARAMETER(size);
    UNREFERENCED_PARAMETER(displayPath);
    UNREFERENCED_PARAMETER(autoRotate);
#endif
    return nullptr;
}

std::shared_ptr<LoadedImage> ExtraCodecDecoders::DecodeFile(const std::wstring& path, bool autoRotate) {
    if (!CanHandleExtension(path)) return nullptr;

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return nullptr;
    std::streamsize fileSize = file.tellg();
    if (fileSize <= 0 || fileSize > 256LL * 1024LL * 1024LL) return nullptr;
    file.seekg(0, std::ios::beg);

    std::vector<uint8_t> buf((size_t)fileSize);
    file.read((char*)buf.data(), fileSize);
    if (file.gcount() != fileSize) return nullptr;

    return DecodeMemory(buf.data(), buf.size(), path, autoRotate);
}
