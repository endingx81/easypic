#include "CustomImageDecoders.h"
#include <fstream>
#include <vector>
#include <string>
#include <cstring>
#include <algorithm>
#include <cmath>

static HBITMAP Create32bppDIB(UINT width, UINT height, void** ppBits) {
    if (width == 0 || height == 0 || width > 32767 || height > 32767) return nullptr;
    if ((size_t)width * height > 268435456ULL) return nullptr; // 최대 1GB 가드

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = (LONG)width;
    bmi.bmiHeader.biHeight = -(LONG)height; // Top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC hdcScreen = GetDC(nullptr);
    HBITMAP hBmp = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, ppBits, nullptr, 0);
    ReleaseDC(nullptr, hdcScreen);

    return hBmp;
}

static inline uint32_t PremultiplyBGRA(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (a == 255) {
        return (0xFFu << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    }
    if (a == 0) return 0;
    uint32_t pr = ((uint32_t)r * a + 127) / 255;
    uint32_t pg = ((uint32_t)g * a + 127) / 255;
    uint32_t pb = ((uint32_t)b * a + 127) / 255;
    return ((uint32_t)a << 24) | (pr << 16) | (pg << 8) | pb;
}

// 32bpp 버퍼에서 전체 알파가 0인 경우 불투명(0xFF)으로 보정
static void NormalizeAllZeroAlpha(uint32_t* pixels, size_t count) {
    bool anyOpaque = false;
    bool anyZero = false;
    for (size_t i = 0; i < count; ++i) {
        uint8_t a = (uint8_t)(pixels[i] >> 24);
        if (a > 0) anyOpaque = true;
        if (a < 255) anyZero = true;
        if (anyOpaque && anyZero) return; // 정상 알파 혼합 이미지
    }
    if (!anyOpaque && anyZero) {
        for (size_t i = 0; i < count; ++i) {
            pixels[i] |= 0xFF000000u;
        }
    }
}

bool CustomImageDecoders::IsCustomFormat(const std::wstring& path) {
    LPCWSTR ext = PathFindExtensionW(path.c_str());
    if (!ext || *ext == L'\0') return false;

    static const wchar_t* customExts[] = {
        L".tga", L".targa", L".psd", L".hdr", L".dds", L".pcx",
        L".ppm", L".pgm", L".pbm", L".pnm", L".pam"
    };

    for (const auto& s : customExts) {
        if (_wcsicmp(ext, s) == 0) return true;
    }
    return false;
}

bool CustomImageDecoders::IsRawFormat(const std::wstring& path) {
    LPCWSTR ext = PathFindExtensionW(path.c_str());
    if (!ext || *ext == L'\0') return false;

    static const wchar_t* rawExts[] = {
        L".dng", L".cr2", L".cr3", L".nef", L".arw",
        L".rw2", L".pef", L".orf", L".raf", L".srw"
    };

    for (const auto& s : rawExts) {
        if (_wcsicmp(ext, s) == 0) return true;
    }
    return false;
}

HBITMAP CustomImageDecoders::Decode(const std::wstring& path, UINT& outWidth, UINT& outHeight) {
    outWidth = 0;
    outHeight = 0;

    LPCWSTR ext = PathFindExtensionW(path.c_str());
    if (!ext) return nullptr;

    if (_wcsicmp(ext, L".tga") == 0 || _wcsicmp(ext, L".targa") == 0) {
        return DecodeTGA(path, outWidth, outHeight);
    } else if (_wcsicmp(ext, L".psd") == 0) {
        return DecodePSD(path, outWidth, outHeight);
    } else if (_wcsicmp(ext, L".hdr") == 0) {
        return DecodeHDR(path, outWidth, outHeight);
    } else if (_wcsicmp(ext, L".dds") == 0) {
        return DecodeDDS(path, outWidth, outHeight);
    } else if (_wcsicmp(ext, L".pcx") == 0) {
        return DecodePCX(path, outWidth, outHeight);
    } else if (_wcsicmp(ext, L".ppm") == 0 || _wcsicmp(ext, L".pgm") == 0 ||
               _wcsicmp(ext, L".pbm") == 0 || _wcsicmp(ext, L".pnm") == 0 ||
               _wcsicmp(ext, L".pam") == 0) {
        return DecodePNM(path, outWidth, outHeight);
    } else if (IsRawFormat(path)) {
        return DecodeRawPreview(path, outWidth, outHeight, nullptr);
    }

    return nullptr;
}

// ============================================================================
// 1. TGA 디코더 (Type 1/2/3/9/10/11, 8/15/16/24/32 bpp, 컬러맵 & RLE)
// ============================================================================
static uint32_t DecodeTgaPixel(const uint8_t* p, int bpp, bool isGray) {
    if (bpp == 8) {
        uint8_t v = p[0];
        return (0xFFu << 24) | ((uint32_t)v << 16) | ((uint32_t)v << 8) | v;
    } else if (bpp == 15 || bpp == 16) {
        uint16_t val = (uint16_t)p[0] | ((uint16_t)p[1] << 8);
        uint8_t r = (uint8_t)(((val >> 10) & 0x1F) * 255 / 31);
        uint8_t g = (uint8_t)(((val >> 5) & 0x1F) * 255 / 31);
        uint8_t b = (uint8_t)((val & 0x1F) * 255 / 31);
        if (isGray) {
            return (0xFFu << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[1] << 8) | p[1];
        }
        return (0xFFu << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    } else if (bpp == 24) {
        return (0xFFu << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
    } else if (bpp == 32) {
        return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
    }
    return 0xFF000000u;
}

HBITMAP CustomImageDecoders::DecodeTGA(const std::wstring& path, UINT& outW, UINT& outH) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return nullptr;

    uint8_t header[18];
    file.read((char*)header, 18);
    if (file.gcount() < 18) return nullptr;

    uint8_t idLength = header[0];
    uint8_t colorMapType = header[1];
    uint8_t imageType = header[2]; // 1,2,3 (raw), 9,10,11 (RLE)
    uint16_t cmFirstIdx = header[3] | (header[4] << 8);
    uint16_t cmLength = header[5] | (header[6] << 8);
    uint8_t cmBpp = header[7];

    uint16_t width = header[12] | (header[13] << 8);
    uint16_t height = header[14] | (header[15] << 8);
    uint8_t bpp = header[16];
    uint8_t desc = header[17];

    if (width == 0 || height == 0) return nullptr;
    if (imageType != 1 && imageType != 2 && imageType != 3 &&
        imageType != 9 && imageType != 10 && imageType != 11) {
        return nullptr;
    }
    if (bpp != 8 && bpp != 15 && bpp != 16 && bpp != 24 && bpp != 32) return nullptr;

    if (idLength > 0) file.seekg(idLength, std::ios::cur);

    bool isColorMapped = (imageType == 1 || imageType == 9);
    bool isGray = (imageType == 3 || imageType == 11);
    bool isRle = (imageType == 9 || imageType == 10 || imageType == 11);

    std::vector<uint32_t> palette;
    if (colorMapType == 1 && cmLength > 0) {
        int cmBytes = (cmBpp + 7) / 8;
        if (cmBytes < 1 || cmBytes > 4) return nullptr;
        std::vector<uint8_t> cmRaw((size_t)cmLength * cmBytes);
        file.read((char*)cmRaw.data(), cmRaw.size());
        if ((size_t)file.gcount() < cmRaw.size()) return nullptr;
        palette.resize(cmFirstIdx + cmLength, 0xFF000000u);
        for (uint16_t i = 0; i < cmLength; ++i) {
            palette[cmFirstIdx + i] = DecodeTgaPixel(&cmRaw[(size_t)i * cmBytes], cmBpp, false);
        }
    } else if (isColorMapped) {
        return nullptr;
    }

    int bytesPerPixel = (bpp + 7) / 8;
    size_t totalPixels = (size_t)width * height;
    std::vector<uint32_t> pixelBuffer(totalPixels, 0xFF000000u);

    auto readOnePixel = [&](const uint8_t* rawPx) -> uint32_t {
        if (isColorMapped) {
            uint32_t idx = (bytesPerPixel == 1) ? rawPx[0] : (uint32_t)(rawPx[0] | (rawPx[1] << 8));
            return (idx < palette.size()) ? palette[idx] : 0xFF000000u;
        }
        return DecodeTgaPixel(rawPx, bpp, isGray);
    };

    if (!isRle) {
        std::vector<uint8_t> raw(totalPixels * bytesPerPixel);
        file.read((char*)raw.data(), raw.size());
        size_t avail = (size_t)file.gcount() / bytesPerPixel;
        size_t lim = std::min(totalPixels, avail);
        for (size_t i = 0; i < lim; ++i) {
            pixelBuffer[i] = readOnePixel(&raw[i * bytesPerPixel]);
        }
    } else {
        size_t currentPixel = 0;
        uint8_t pxBuf[4] = {};
        while (currentPixel < totalPixels && file) {
            int hdr = file.get();
            if (hdr == EOF) break;
            int count = (hdr & 0x7F) + 1;
            if (hdr & 0x80) {
                file.read((char*)pxBuf, bytesPerPixel);
                if (file.gcount() < bytesPerPixel) break;
                uint32_t col = readOnePixel(pxBuf);
                for (int i = 0; i < count && currentPixel < totalPixels; ++i) {
                    pixelBuffer[currentPixel++] = col;
                }
            } else {
                for (int i = 0; i < count && currentPixel < totalPixels; ++i) {
                    file.read((char*)pxBuf, bytesPerPixel);
                    if (file.gcount() < bytesPerPixel) break;
                    pixelBuffer[currentPixel++] = readOnePixel(pxBuf);
                }
            }
        }
    }

    if (bpp == 32) {
        NormalizeAllZeroAlpha(pixelBuffer.data(), totalPixels);
        for (size_t i = 0; i < totalPixels; ++i) {
            uint32_t c = pixelBuffer[i];
            uint8_t a = (uint8_t)(c >> 24);
            if (a < 255) {
                pixelBuffer[i] = PremultiplyBGRA((uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c, a);
            }
        }
    }

    void* pBits = nullptr;
    HBITMAP hBmp = Create32bppDIB(width, height, &pBits);
    if (!hBmp || !pBits) return nullptr;

    uint32_t* pDest = (uint32_t*)pBits;
    bool isTopDown = (desc & 0x20) != 0;
    bool isRightToLeft = (desc & 0x10) != 0;
    for (uint32_t y = 0; y < height; ++y) {
        size_t srcY = isTopDown ? y : (height - 1 - y);
        if (!isRightToLeft) {
            memcpy(&pDest[y * width], &pixelBuffer[srcY * width], width * sizeof(uint32_t));
        } else {
            for (uint32_t x = 0; x < width; ++x) {
                pDest[y * width + x] = pixelBuffer[srcY * width + (width - 1 - x)];
            }
        }
    }

    outW = width;
    outH = height;
    return hBmp;
}

// ============================================================================
// 2. PSD 디코더 (Bitmap 1bpp, Grayscale 8/16, Indexed 8, RGB 8/16, CMYK 8/16)
// ============================================================================
static uint32_t ReadBe32(std::ifstream& f) {
    uint8_t b[4] = {};
    f.read((char*)b, 4);
    return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
}
static uint16_t ReadBe16(std::ifstream& f) {
    uint8_t b[2] = {};
    f.read((char*)b, 2);
    return ((uint16_t)b[0] << 8) | b[1];
}

HBITMAP CustomImageDecoders::DecodePSD(const std::wstring& path, UINT& outW, UINT& outH) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return nullptr;

    char sig[4];
    file.read(sig, 4);
    if (file.gcount() < 4 || memcmp(sig, "8BPS", 4) != 0) return nullptr;

    uint16_t ver = ReadBe16(file);
    if (ver != 1 && ver != 2) return nullptr; // PSD(1) or PSB(2)

    file.seekg(6, std::ios::cur); // Reserved
    uint16_t channels = ReadBe16(file);
    uint32_t height = ReadBe32(file);
    uint32_t width = ReadBe32(file);
    uint16_t depth = ReadBe16(file);
    uint16_t colorMode = ReadBe16(file); // 0:Bitmap, 1:Gray, 2:Indexed, 3:RGB, 4:CMYK

    if (width == 0 || height == 0 || width > 32767 || height > 32767) return nullptr;
    if (depth != 1 && depth != 8 && depth != 16) return nullptr;
    if (colorMode > 4) return nullptr;
    if (channels == 0 || channels > 16) return nullptr;

    // Color Mode Data (Indexed 모드 시 768바이트 팔레트)
    uint32_t colorModeDataLen = ReadBe32(file);
    std::vector<uint8_t> paletteData;
    if (colorMode == 2 && colorModeDataLen >= 768) {
        paletteData.resize(colorModeDataLen);
        file.read((char*)paletteData.data(), colorModeDataLen);
    } else {
        file.seekg(colorModeDataLen, std::ios::cur);
    }

    // Image Resources
    uint32_t imgResourcesLen = ReadBe32(file);
    file.seekg(imgResourcesLen, std::ios::cur);

    // Layer and Mask Information
    if (ver == 2) {
        uint64_t lmHi = ReadBe32(file);
        uint64_t lmLo = ReadBe32(file);
        uint64_t layerMaskLen64 = (lmHi << 32) | lmLo;
        file.seekg((std::streamoff)layerMaskLen64, std::ios::cur);
    } else {
        uint32_t layerMaskLen = ReadBe32(file);
        file.seekg(layerMaskLen, std::ios::cur);
    }

    uint16_t compression = ReadBe16(file); // 0: Raw, 1: PackBits RLE
    if (compression != 0 && compression != 1) return nullptr;

    size_t totalPixels = (size_t)width * height;
    size_t bytesPerRow = (depth == 1) ? ((width + 7) / 8) : ((size_t)width * (depth / 8));
    size_t bytesPerChannel = bytesPerRow * height;

    int channelsToRead = std::min<int>(channels, (colorMode == 4) ? 5 : 4);
    std::vector<std::vector<uint8_t>> chBytes(channelsToRead, std::vector<uint8_t>(bytesPerChannel, 0));

    if (compression == 0) {
        for (int c = 0; c < channelsToRead; ++c) {
            file.read((char*)chBytes[c].data(), bytesPerChannel);
        }
    } else {
        size_t totalScanlines = (size_t)height * channels;
        std::vector<uint32_t> lineLengths(totalScanlines, 0);
        for (size_t i = 0; i < totalScanlines; ++i) {
            lineLengths[i] = (ver == 2) ? ReadBe32(file) : ReadBe16(file);
        }

        for (int c = 0; c < channelsToRead; ++c) {
            size_t destIdx = 0;
            for (uint32_t y = 0; y < height; ++y) {
                uint32_t lineLen = lineLengths[(size_t)c * height + y];
                uint32_t readBytes = 0;
                size_t rowEnd = (size_t)(y + 1) * bytesPerRow;
                while (readBytes < lineLen && file) {
                    int bVal = file.get();
                    if (bVal == EOF) break;
                    int8_t n = (int8_t)bVal;
                    readBytes++;
                    if (n >= 0) {
                        int count = n + 1;
                        for (int k = 0; k < count && readBytes < lineLen; ++k) {
                            int v = file.get();
                            if (v == EOF) break;
                            readBytes++;
                            if (destIdx < rowEnd) chBytes[c][destIdx++] = (uint8_t)v;
                        }
                    } else if (n != -128) {
                        int count = -n + 1;
                        int v = file.get();
                        if (v == EOF) break;
                        readBytes++;
                        for (int k = 0; k < count; ++k) {
                            if (destIdx < rowEnd) chBytes[c][destIdx++] = (uint8_t)v;
                        }
                    }
                }
                destIdx = rowEnd;
            }
        }
    }

    auto sampleCh = [&](int c, size_t idx) -> uint8_t {
        if (c >= channelsToRead) return 255;
        if (depth == 8) return chBytes[c][idx];
        // 16-bit big-endian: 상위 바이트 사용
        return chBytes[c][idx * 2];
    };

    void* pBits = nullptr;
    HBITMAP hBmp = Create32bppDIB(width, height, &pBits);
    if (!hBmp || !pBits) return nullptr;

    uint32_t* pDest = (uint32_t*)pBits;

    if (colorMode == 0) { // 1-bit Bitmap (0=White, 1=Black in PSD)
        for (uint32_t y = 0; y < height; ++y) {
            for (uint32_t x = 0; x < width; ++x) {
                uint8_t byteVal = chBytes[0][(size_t)y * bytesPerRow + (x / 8)];
                bool isBlack = ((byteVal >> (7 - (x % 8))) & 1) != 0;
                pDest[(size_t)y * width + x] = isBlack ? 0xFF000000u : 0xFFFFFFFFu;
            }
        }
    } else if (colorMode == 1) { // Grayscale
        for (size_t i = 0; i < totalPixels; ++i) {
            uint8_t g = sampleCh(0, i);
            uint8_t a = (channelsToRead > 1) ? sampleCh(1, i) : 255;
            pDest[i] = PremultiplyBGRA(g, g, g, a);
        }
    } else if (colorMode == 2 && paletteData.size() >= 768) { // Indexed
        for (size_t i = 0; i < totalPixels; ++i) {
            uint8_t idx = chBytes[0][i];
            uint8_t r = paletteData[idx];
            uint8_t g = paletteData[256 + idx];
            uint8_t b = paletteData[512 + idx];
            uint8_t a = (channelsToRead > 1) ? sampleCh(1, i) : 255;
            pDest[i] = PremultiplyBGRA(r, g, b, a);
        }
    } else if (colorMode == 4 && channelsToRead >= 4) { // CMYK (PSD CMYK는 0=100%잉크, 255=0%잉크 반전 저장)
        for (size_t i = 0; i < totalPixels; ++i) {
            uint8_t cVal = sampleCh(0, i);
            uint8_t mVal = sampleCh(1, i);
            uint8_t yVal = sampleCh(2, i);
            uint8_t kVal = sampleCh(3, i);
            uint8_t a = (channelsToRead >= 5) ? sampleCh(4, i) : 255;
            uint8_t r = (uint8_t)(((uint32_t)cVal * kVal + 127) / 255);
            uint8_t g = (uint8_t)(((uint32_t)mVal * kVal + 127) / 255);
            uint8_t b = (uint8_t)(((uint32_t)yVal * kVal + 127) / 255);
            pDest[i] = PremultiplyBGRA(r, g, b, a);
        }
    } else { // RGB
        for (size_t i = 0; i < totalPixels; ++i) {
            uint8_t r = sampleCh(0, i);
            uint8_t g = (channelsToRead > 1) ? sampleCh(1, i) : r;
            uint8_t b = (channelsToRead > 2) ? sampleCh(2, i) : r;
            uint8_t a = (channelsToRead > 3) ? sampleCh(3, i) : 255;
            pDest[i] = PremultiplyBGRA(r, g, b, a);
        }
    }

    outW = width;
    outH = height;
    return hBmp;
}

// ============================================================================
// 3. HDR (Radiance RGBE) 디코더 (New RLE, Old RLE, Uncompressed RGBE 지원)
// ============================================================================
HBITMAP CustomImageDecoders::DecodeHDR(const std::wstring& path, UINT& outW, UINT& outH) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return nullptr;

    std::string line;
    std::getline(file, line);
    if (line.substr(0, 10) != "#?RADIANCE" && line.substr(0, 7) != "#?RGBE") {
        return nullptr;
    }

    float exposure = 1.0f;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) break;
        if (line.rfind("EXPOSURE=", 0) == 0) {
            float e = (float)atof(line.c_str() + 9);
            if (e > 0.0f) exposure *= e;
        }
    }

    if (!std::getline(file, line)) return nullptr;
    if (!line.empty() && line.back() == '\r') line.pop_back();

    int width = 0, height = 0;
    char ySign = '-', xSign = '+';
    if (sscanf_s(line.c_str(), "%cY %d %cX %d", &ySign, 1, &height, &xSign, 1, &width) != 4) {
        return nullptr;
    }
    if (width <= 0 || height <= 0 || width > 32767 || height > 32767) return nullptr;

    void* pBits = nullptr;
    HBITMAP hBmp = Create32bppDIB(width, height, &pBits);
    if (!hBmp || !pBits) return nullptr;

    uint32_t* pDest = (uint32_t*)pBits;
    std::vector<uint8_t> rgbe(width * 4);
    float invExposure = (exposure > 0.0f) ? (1.0f / exposure) : 1.0f;

    for (int row = 0; row < height; ++row) {
        int dstY = (ySign == '-') ? row : (height - 1 - row);
        uint8_t hdr4[4] = {};
        file.read((char*)hdr4, 4);
        if (file.gcount() < 4) break;

        if (hdr4[0] == 2 && hdr4[1] == 2 && !(hdr4[2] & 0x80) && (((int)hdr4[2] << 8) | hdr4[3]) == width) {
            // New RLE
            std::vector<uint8_t> chData((size_t)width * 4);
            for (int ch = 0; ch < 4; ++ch) {
                int count = 0;
                while (count < width && file) {
                    int v = file.get();
                    if (v == EOF) break;
                    uint8_t val = (uint8_t)v;
                    if (val > 128) {
                        int run = val - 128;
                        int bv = file.get();
                        if (bv == EOF) break;
                        for (int i = 0; i < run && count < width; ++i) {
                            chData[(size_t)ch * width + (count++)] = (uint8_t)bv;
                        }
                    } else {
                        int run = val;
                        for (int i = 0; i < run && count < width; ++i) {
                            int bv = file.get();
                            if (bv == EOF) break;
                            chData[(size_t)ch * width + (count++)] = (uint8_t)bv;
                        }
                    }
                }
            }
            for (int x = 0; x < width; ++x) {
                rgbe[x * 4 + 0] = chData[0 * width + x];
                rgbe[x * 4 + 1] = chData[1 * width + x];
                rgbe[x * 4 + 2] = chData[2 * width + x];
                rgbe[x * 4 + 3] = chData[3 * width + x];
            }
        } else {
            // Uncompressed or Old RLE
            rgbe[0] = hdr4[0];
            rgbe[1] = hdr4[1];
            rgbe[2] = hdr4[2];
            rgbe[3] = hdr4[3];
            int x = 1;
            int rshift = 0;
            while (x < width && file) {
                uint8_t p[4] = {};
                file.read((char*)p, 4);
                if (file.gcount() < 4) break;
                if (p[0] == 1 && p[1] == 1 && p[2] == 1) {
                    int run = p[3] << rshift;
                    for (int k = 0; k < run && x < width; ++k, ++x) {
                        rgbe[x * 4 + 0] = rgbe[(x - 1) * 4 + 0];
                        rgbe[x * 4 + 1] = rgbe[(x - 1) * 4 + 1];
                        rgbe[x * 4 + 2] = rgbe[(x - 1) * 4 + 2];
                        rgbe[x * 4 + 3] = rgbe[(x - 1) * 4 + 3];
                    }
                    rshift += 8;
                } else {
                    rgbe[x * 4 + 0] = p[0];
                    rgbe[x * 4 + 1] = p[1];
                    rgbe[x * 4 + 2] = p[2];
                    rgbe[x * 4 + 3] = p[3];
                    x++;
                    rshift = 0;
                }
            }
        }

        for (int x = 0; x < width; ++x) {
            int dstX = (xSign == '+') ? x : (width - 1 - x);
            uint8_t r = rgbe[x * 4 + 0];
            uint8_t g = rgbe[x * 4 + 1];
            uint8_t b = rgbe[x * 4 + 2];
            uint8_t e = rgbe[x * 4 + 3];
            if (e == 0) {
                pDest[(size_t)dstY * width + dstX] = 0xFF000000u;
            } else {
                float f = ldexp(1.0f, (int)e - (128 + 8)) * invExposure;
                int ir = std::min(255, (int)(powf(std::max(0.0f, r * f), 1.0f / 2.2f) * 255.0f));
                int ig = std::min(255, (int)(powf(std::max(0.0f, g * f), 1.0f / 2.2f) * 255.0f));
                int ib = std::min(255, (int)(powf(std::max(0.0f, b * f), 1.0f / 2.2f) * 255.0f));
                pDest[(size_t)dstY * width + dstX] = 0xFF000000u | ((uint32_t)ir << 16) | ((uint32_t)ig << 8) | (uint32_t)ib;
            }
        }
    }

    outW = width;
    outH = height;
    return hBmp;
}

// ============================================================================
// 4. DDS 디코더 (DXT1, DXT3, DXT5, ATI1/BC4, ATI2/BC5, DX10, Uncompressed)
// ============================================================================
struct DdsPixelFormat {
    uint32_t size;
    uint32_t flags;
    uint32_t fourCC;
    uint32_t rgbBitCount;
    uint32_t rMask, gMask, bMask, aMask;
};

struct DdsHeader {
    uint32_t size;
    uint32_t flags;
    uint32_t height;
    uint32_t width;
    uint32_t pitchOrLinearSize;
    uint32_t depth;
    uint32_t mipMapCount;
    uint32_t reserved1[11];
    DdsPixelFormat ddspf;
    uint32_t caps[4];
    uint32_t reserved2;
};

struct DdsHeaderDX10 {
    uint32_t dxgiFormat;
    uint32_t resourceDimension;
    uint32_t miscFlag;
    uint32_t arraySize;
    uint32_t miscFlags2;
};

static void DecodeDxtColorBlock(const uint8_t* block, uint32_t* outPixels, int stride, bool allow1BitAlpha) {
    uint16_t c0 = block[0] | (block[1] << 8);
    uint16_t c1 = block[2] | (block[3] << 8);

    uint8_t r0 = (uint8_t)(((c0 >> 11) & 0x1F) * 255 / 31);
    uint8_t g0 = (uint8_t)(((c0 >> 5) & 0x3F) * 255 / 63);
    uint8_t b0 = (uint8_t)((c0 & 0x1F) * 255 / 31);

    uint8_t r1 = (uint8_t)(((c1 >> 11) & 0x1F) * 255 / 31);
    uint8_t g1 = (uint8_t)(((c1 >> 5) & 0x3F) * 255 / 63);
    uint8_t b1 = (uint8_t)((c1 & 0x1F) * 255 / 31);

    uint32_t colors[4];
    colors[0] = 0xFF000000u | ((uint32_t)r0 << 16) | ((uint32_t)g0 << 8) | b0;
    colors[1] = 0xFF000000u | ((uint32_t)r1 << 16) | ((uint32_t)g1 << 8) | b1;

    if (c0 > c1 || !allow1BitAlpha) {
        colors[2] = 0xFF000000u | (((2 * r0 + r1) / 3) << 16) | (((2 * g0 + g1) / 3) << 8) | ((2 * b0 + b1) / 3);
        colors[3] = 0xFF000000u | (((r0 + 2 * r1) / 3) << 16) | (((g0 + 2 * g1) / 3) << 8) | ((b0 + 2 * b1) / 3);
    } else {
        colors[2] = 0xFF000000u | (((r0 + r1) / 2) << 16) | (((g0 + g1) / 2) << 8) | ((b0 + b1) / 2);
        colors[3] = 0x00000000u;
    }

    uint32_t lookup = block[4] | ((uint32_t)block[5] << 8) | ((uint32_t)block[6] << 16) | ((uint32_t)block[7] << 24);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            int code = (lookup >> (2 * (y * 4 + x))) & 3;
            outPixels[y * stride + x] = colors[code];
        }
    }
}

static void DecodeBc4ChannelBlock(const uint8_t* block, uint8_t outVals[16]) {
    uint8_t a0 = block[0];
    uint8_t a1 = block[1];
    uint8_t lut[8];
    lut[0] = a0;
    lut[1] = a1;
    if (a0 > a1) {
        for (int i = 0; i < 6; ++i) lut[2 + i] = (uint8_t)(((6 - i) * a0 + (1 + i) * a1) / 7);
    } else {
        for (int i = 0; i < 4; ++i) lut[2 + i] = (uint8_t)(((4 - i) * a0 + (1 + i) * a1) / 5);
        lut[6] = 0;
        lut[7] = 255;
    }
    uint64_t bits = 0;
    for (int i = 0; i < 6; ++i) bits |= ((uint64_t)block[2 + i]) << (8 * i);
    for (int i = 0; i < 16; ++i) {
        outVals[i] = lut[(bits >> (3 * i)) & 7];
    }
}

static uint8_t ExtractMaskedChannel(uint32_t pixel, uint32_t mask, uint8_t defaultVal) {
    if (mask == 0) return defaultVal;
    int shift = 0;
    uint32_t m = mask;
    while ((m & 1) == 0) {
        m >>= 1;
        shift++;
    }
    uint32_t raw = (pixel & mask) >> shift;
    if (m == 0xFF) return (uint8_t)raw;
    return (uint8_t)((raw * 255 + (m / 2)) / m);
}

HBITMAP CustomImageDecoders::DecodeDDS(const std::wstring& path, UINT& outW, UINT& outH) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return nullptr;

    char magic[4];
    file.read(magic, 4);
    if (file.gcount() < 4 || memcmp(magic, "DDS ", 4) != 0) return nullptr;

    DdsHeader header = {};
    file.read((char*)&header, sizeof(header));
    if (file.gcount() < (std::streamsize)sizeof(header)) return nullptr;

    uint32_t width = header.width;
    uint32_t height = header.height;
    if (width == 0 || height == 0 || width > 32767 || height > 32767) return nullptr;

    const uint32_t DDPF_ALPHAPIXELS = 0x1;
    const uint32_t DDPF_ALPHA = 0x2;
    const uint32_t DDPF_FOURCC = 0x4;
    const uint32_t DDPF_RGB = 0x40;
    const uint32_t DDPF_LUMINANCE = 0x20000;

    enum class DdsFmt { Unknown, BC1, BC2, BC3, BC4, BC5, Uncompressed };
    DdsFmt fmt = DdsFmt::Unknown;

    uint32_t fourCC = (header.ddspf.flags & DDPF_FOURCC) ? header.ddspf.fourCC : 0;
    uint32_t dxgiFmt = 0;
    if (fourCC == 0x30315844) { // "DX10"
        DdsHeaderDX10 dx10 = {};
        file.read((char*)&dx10, sizeof(dx10));
        if (file.gcount() < (std::streamsize)sizeof(dx10)) return nullptr;
        dxgiFmt = dx10.dxgiFormat;
        if (dxgiFmt >= 70 && dxgiFmt <= 72) fmt = DdsFmt::BC1;
        else if (dxgiFmt >= 73 && dxgiFmt <= 75) fmt = DdsFmt::BC2;
        else if (dxgiFmt >= 76 && dxgiFmt <= 78) fmt = DdsFmt::BC3;
        else if (dxgiFmt >= 79 && dxgiFmt <= 81) fmt = DdsFmt::BC4;
        else if (dxgiFmt >= 82 && dxgiFmt <= 84) fmt = DdsFmt::BC5;
        else if (dxgiFmt == 87 || dxgiFmt == 88 || dxgiFmt == 91 || dxgiFmt == 28 || dxgiFmt == 29) fmt = DdsFmt::Uncompressed;
        else return nullptr; // BC6H/BC7 등 특수 포맷은 Windows WIC DDS 디코더로 넘김
    } else if (fourCC == 0x31545844) fmt = DdsFmt::BC1; // DXT1
    else if (fourCC == 0x32545844 || fourCC == 0x33545844) fmt = DdsFmt::BC2; // DXT2/DXT3
    else if (fourCC == 0x34545844 || fourCC == 0x35545844) fmt = DdsFmt::BC3; // DXT4/DXT5
    else if (fourCC == 0x31495441 || fourCC == 0x55344342) fmt = DdsFmt::BC4; // ATI1 / BC4U
    else if (fourCC == 0x32495441 || fourCC == 0x55354342) fmt = DdsFmt::BC5; // ATI2 / BC5U
    else if (fourCC == 0 && (header.ddspf.flags & (DDPF_RGB | DDPF_LUMINANCE | DDPF_ALPHA))) fmt = DdsFmt::Uncompressed;
    else return nullptr; // 미지원 FourCC는 WIC DDS 디코더로 안전 폴백

    void* pBits = nullptr;
    HBITMAP hBmp = Create32bppDIB(width, height, &pBits);
    if (!hBmp || !pBits) return nullptr;
    uint32_t* pDest = (uint32_t*)pBits;

    int blockCountX = (width + 3) / 4;
    int blockCountY = (height + 3) / 4;

    if (fmt == DdsFmt::BC1 || fmt == DdsFmt::BC4) {
        std::vector<uint8_t> data((size_t)blockCountX * blockCountY * 8);
        file.read((char*)data.data(), data.size());
        for (int by = 0; by < blockCountY; ++by) {
            for (int bx = 0; bx < blockCountX; ++bx) {
                const uint8_t* blk = &data[((size_t)by * blockCountX + bx) * 8];
                uint32_t px[16];
                if (fmt == DdsFmt::BC1) {
                    DecodeDxtColorBlock(blk, px, 4, true);
                } else {
                    uint8_t vals[16];
                    DecodeBc4ChannelBlock(blk, vals);
                    for (int i = 0; i < 16; ++i) px[i] = 0xFF000000u | ((uint32_t)vals[i] << 16) | ((uint32_t)vals[i] << 8) | vals[i];
                }
                for (int y = 0; y < 4 && (by * 4 + y) < (int)height; ++y) {
                    for (int x = 0; x < 4 && (bx * 4 + x) < (int)width; ++x) {
                        uint32_t c = px[y * 4 + x];
                        pDest[(size_t)(by * 4 + y) * width + (bx * 4 + x)] =
                            PremultiplyBGRA((uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c, (uint8_t)(c >> 24));
                    }
                }
            }
        }
    } else if (fmt == DdsFmt::BC2 || fmt == DdsFmt::BC3 || fmt == DdsFmt::BC5) {
        std::vector<uint8_t> data((size_t)blockCountX * blockCountY * 16);
        file.read((char*)data.data(), data.size());
        for (int by = 0; by < blockCountY; ++by) {
            for (int bx = 0; bx < blockCountX; ++bx) {
                const uint8_t* blk = &data[((size_t)by * blockCountX + bx) * 16];
                uint32_t px[16] = {};
                if (fmt == DdsFmt::BC2) {
                    DecodeDxtColorBlock(blk + 8, px, 4, false);
                    for (int i = 0; i < 16; ++i) {
                        uint16_t row = blk[(i / 4) * 2] | (blk[(i / 4) * 2 + 1] << 8);
                        uint8_t a4 = (uint8_t)((row >> (4 * (i % 4))) & 0xF);
                        uint8_t a = (uint8_t)(a4 * 255 / 15);
                        px[i] = PremultiplyBGRA((uint8_t)(px[i] >> 16), (uint8_t)(px[i] >> 8), (uint8_t)px[i], a);
                    }
                } else if (fmt == DdsFmt::BC3) {
                    uint8_t alphas[16];
                    DecodeBc4ChannelBlock(blk, alphas);
                    DecodeDxtColorBlock(blk + 8, px, 4, false);
                    for (int i = 0; i < 16; ++i) {
                        px[i] = PremultiplyBGRA((uint8_t)(px[i] >> 16), (uint8_t)(px[i] >> 8), (uint8_t)px[i], alphas[i]);
                    }
                } else { // BC5 (RG normal map)
                    uint8_t rVals[16], gVals[16];
                    DecodeBc4ChannelBlock(blk, rVals);
                    DecodeBc4ChannelBlock(blk + 8, gVals);
                    for (int i = 0; i < 16; ++i) {
                        px[i] = 0xFF000000u | ((uint32_t)rVals[i] << 16) | ((uint32_t)gVals[i] << 8) | 128u;
                    }
                }
                for (int y = 0; y < 4 && (by * 4 + y) < (int)height; ++y) {
                    for (int x = 0; x < 4 && (bx * 4 + x) < (int)width; ++x) {
                        pDest[(size_t)(by * 4 + y) * width + (bx * 4 + x)] = px[y * 4 + x];
                    }
                }
            }
        }
    } else { // Uncompressed
        uint32_t bpp = (dxgiFmt != 0) ? 32 : header.ddspf.rgbBitCount;
        if (bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32) {
            DeleteObject(hBmp);
            return nullptr;
        }
        int bytesPerPx = bpp / 8;
        size_t totalPixels = (size_t)width * height;
        std::vector<uint8_t> raw(totalPixels * bytesPerPx);
        file.read((char*)raw.data(), raw.size());

        uint32_t rMask = header.ddspf.rMask;
        uint32_t gMask = header.ddspf.gMask;
        uint32_t bMask = header.ddspf.bMask;
        uint32_t aMask = (header.ddspf.flags & (DDPF_ALPHAPIXELS | DDPF_ALPHA)) ? header.ddspf.aMask : 0;

        if (dxgiFmt == 28 || dxgiFmt == 29) { // R8G8B8A8
            rMask = 0x000000FFu; gMask = 0x0000FF00u; bMask = 0x00FF0000u; aMask = 0xFF000000u;
        } else if (dxgiFmt == 87 || dxgiFmt == 91) { // B8G8R8A8
            bMask = 0x000000FFu; gMask = 0x0000FF00u; rMask = 0x00FF0000u; aMask = 0xFF000000u;
        } else if (dxgiFmt == 88) { // B8G8R8X8
            bMask = 0x000000FFu; gMask = 0x0000FF00u; rMask = 0x00FF0000u; aMask = 0;
        }

        for (size_t i = 0; i < totalPixels; ++i) {
            uint32_t v = 0;
            for (int b = 0; b < bytesPerPx; ++b) {
                v |= ((uint32_t)raw[i * bytesPerPx + b]) << (8 * b);
            }
            if ((header.ddspf.flags & DDPF_LUMINANCE) && rMask != 0) {
                uint8_t lum = ExtractMaskedChannel(v, rMask, 0);
                uint8_t a = ExtractMaskedChannel(v, aMask, 255);
                pDest[i] = PremultiplyBGRA(lum, lum, lum, a);
            } else {
                uint8_t r = ExtractMaskedChannel(v, rMask, 0);
                uint8_t g = ExtractMaskedChannel(v, gMask, 0);
                uint8_t b = ExtractMaskedChannel(v, bMask, 0);
                uint8_t a = ExtractMaskedChannel(v, aMask, 255);
                pDest[i] = PremultiplyBGRA(r, g, b, a);
            }
        }
    }

    outW = width;
    outH = height;
    return hBmp;
}

// ============================================================================
// 5. PCX 디코더 (1bpp, 4-plane 16색, 8bpp VGA 256색 팔레트, 24bpp RGB, 32bpp RGBA)
// ============================================================================
HBITMAP CustomImageDecoders::DecodePCX(const std::wstring& path, UINT& outW, UINT& outH) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return nullptr;
    std::streamsize fileSize = file.tellg();
    if (fileSize < 128) return nullptr;
    file.seekg(0, std::ios::beg);

    uint8_t header[128];
    file.read((char*)header, 128);
    if (header[0] != 0x0A) return nullptr;

    uint16_t xmin = header[4] | (header[5] << 8);
    uint16_t ymin = header[6] | (header[7] << 8);
    uint16_t xmax = header[8] | (header[9] << 8);
    uint16_t ymax = header[10] | (header[11] << 8);
    if (xmax < xmin || ymax < ymin) return nullptr;

    uint32_t width = xmax - xmin + 1;
    uint32_t height = ymax - ymin + 1;
    uint8_t bpp = header[3];
    uint8_t nPlanes = header[65];
    uint16_t bytesPerLine = header[66] | (header[67] << 8);

    if (width == 0 || height == 0 || bytesPerLine == 0) return nullptr;
    if (nPlanes != 1 && nPlanes != 3 && nPlanes != 4) return nullptr;
    if (bpp != 1 && bpp != 2 && bpp != 4 && bpp != 8) return nullptr;

    // 256색 VGA 팔레트 확인 (파일 끝 769바이트 전이 0x0C)
    uint8_t vgaPal[768] = {};
    bool hasVgaPal = false;
    if (bpp == 8 && nPlanes == 1 && fileSize >= 128 + 769) {
        std::streampos saved = file.tellg();
        file.seekg(fileSize - 769, std::ios::beg);
        uint8_t marker = 0;
        file.read((char*)&marker, 1);
        if (marker == 0x0C) {
            file.read((char*)vgaPal, 768);
            if (file.gcount() == 768) hasVgaPal = true;
        }
        file.seekg(saved, std::ios::beg);
    }

    void* pBits = nullptr;
    HBITMAP hBmp = Create32bppDIB(width, height, &pBits);
    if (!hBmp || !pBits) return nullptr;

    uint32_t* pDest = (uint32_t*)pBits;
    std::vector<uint8_t> scanline((size_t)bytesPerLine * nPlanes, 0);

    for (uint32_t y = 0; y < height; ++y) {
        size_t scanIdx = 0;
        while (scanIdx < scanline.size() && file) {
            int bv = file.get();
            if (bv == EOF) break;
            uint8_t byte = (uint8_t)bv;
            if ((byte & 0xC0) == 0xC0) {
                int run = byte & 0x3F;
                int vv = file.get();
                if (vv == EOF) break;
                for (int i = 0; i < run && scanIdx < scanline.size(); ++i) {
                    scanline[scanIdx++] = (uint8_t)vv;
                }
            } else {
                scanline[scanIdx++] = byte;
            }
        }

        if (nPlanes == 3 && bpp == 8) {
            for (uint32_t x = 0; x < width; ++x) {
                pDest[(size_t)y * width + x] = 0xFF000000u |
                    ((uint32_t)scanline[x] << 16) |
                    ((uint32_t)scanline[bytesPerLine + x] << 8) |
                    (uint32_t)scanline[bytesPerLine * 2 + x];
            }
        } else if (nPlanes == 4 && bpp == 8) {
            for (uint32_t x = 0; x < width; ++x) {
                pDest[(size_t)y * width + x] = PremultiplyBGRA(
                    scanline[x], scanline[bytesPerLine + x], scanline[bytesPerLine * 2 + x], scanline[bytesPerLine * 3 + x]);
            }
        } else if (nPlanes == 1 && bpp == 8) {
            for (uint32_t x = 0; x < width; ++x) {
                uint8_t idx = scanline[x];
                if (hasVgaPal) {
                    pDest[(size_t)y * width + x] = 0xFF000000u |
                        ((uint32_t)vgaPal[idx * 3 + 0] << 16) |
                        ((uint32_t)vgaPal[idx * 3 + 1] << 8) |
                        (uint32_t)vgaPal[idx * 3 + 2];
                } else {
                    pDest[(size_t)y * width + x] = 0xFF000000u | ((uint32_t)idx << 16) | ((uint32_t)idx << 8) | idx;
                }
            }
        } else if (bpp == 1 && nPlanes == 1) {
            for (uint32_t x = 0; x < width; ++x) {
                bool bit = ((scanline[x / 8] >> (7 - (x % 8))) & 1) != 0;
                pDest[(size_t)y * width + x] = bit ? 0xFFFFFFFFu : 0xFF000000u;
            }
        } else if (bpp == 1 && nPlanes == 4) { // 16색 EGA
            for (uint32_t x = 0; x < width; ++x) {
                uint8_t idx = 0;
                for (int p = 0; p < 4; ++p) {
                    if ((scanline[(size_t)p * bytesPerLine + x / 8] >> (7 - (x % 8))) & 1) {
                        idx |= (1u << p);
                    }
                }
                uint8_t r = header[16 + idx * 3 + 0];
                uint8_t g = header[16 + idx * 3 + 1];
                uint8_t b = header[16 + idx * 3 + 2];
                pDest[(size_t)y * width + x] = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
            }
        }
    }

    outW = width;
    outH = height;
    return hBmp;
}

// ============================================================================
// 6. Netpbm (P1~P6: PBM, PGM, PPM, PNM + P7: PAM) 전체 규격 디코더
// ============================================================================
static std::string ReadPnmToken(std::ifstream& f) {
    std::string tok;
    char ch = 0;
    while (f.get(ch)) {
        if (ch == '#') {
            std::string dummy;
            std::getline(f, dummy);
            continue;
        }
        if (!isspace((unsigned char)ch)) {
            tok.push_back(ch);
            break;
        }
    }
    while (f.get(ch)) {
        if (ch == '#') {
            std::string dummy;
            std::getline(f, dummy);
            break;
        }
        if (isspace((unsigned char)ch)) break;
        tok.push_back(ch);
    }
    return tok;
}

HBITMAP CustomImageDecoders::DecodePNM(const std::wstring& path, UINT& outW, UINT& outH) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return nullptr;

    std::string magic = ReadPnmToken(file);
    if (magic.size() != 2 || magic[0] != 'P') return nullptr;
    char kind = magic[1];
    if (kind < '1' || kind > '7') return nullptr;

    int width = 0, height = 0, maxVal = 1, depth = 1;
    if (kind == '7') {
        // PAM 헤더 파싱
        std::string line;
        while (std::getline(file, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line == "ENDHDR") break;
            if (line.rfind("WIDTH ", 0) == 0) width = atoi(line.c_str() + 6);
            else if (line.rfind("HEIGHT ", 0) == 0) height = atoi(line.c_str() + 7);
            else if (line.rfind("DEPTH ", 0) == 0) depth = atoi(line.c_str() + 6);
            else if (line.rfind("MAXVAL ", 0) == 0) maxVal = atoi(line.c_str() + 7);
        }
    } else {
        width = atoi(ReadPnmToken(file).c_str());
        height = atoi(ReadPnmToken(file).c_str());
        if (kind == '1' || kind == '4') {
            maxVal = 1;
            depth = 1;
        } else {
            maxVal = atoi(ReadPnmToken(file).c_str());
            depth = (kind == '3' || kind == '6') ? 3 : 1;
        }
    }

    if (width <= 0 || height <= 0 || maxVal <= 0 || depth <= 0 || depth > 4) return nullptr;

    void* pBits = nullptr;
    HBITMAP hBmp = Create32bppDIB(width, height, &pBits);
    if (!hBmp || !pBits) return nullptr;

    uint32_t* pDest = (uint32_t*)pBits;
    size_t total = (size_t)width * height;

    auto scaleToByte = [&](int v) -> uint8_t {
        if (v <= 0) return 0;
        if (v >= maxVal) return 255;
        return (uint8_t)((v * 255 + (maxVal / 2)) / maxVal);
    };

    if (kind == '1') { // ASCII PBM (0=white, 1=black)
        size_t i = 0;
        char ch = 0;
        while (i < total && file.get(ch)) {
            if (ch == '#') {
                std::string dummy;
                std::getline(file, dummy);
                continue;
            }
            if (ch == '0' || ch == '1') {
                pDest[i++] = (ch == '1') ? 0xFF000000u : 0xFFFFFFFFu;
            }
        }
    } else if (kind == '4') { // Binary PBM (1=black, MSB first per row)
        size_t rowBytes = ((size_t)width + 7) / 8;
        std::vector<uint8_t> row(rowBytes);
        for (int y = 0; y < height; ++y) {
            file.read((char*)row.data(), rowBytes);
            for (int x = 0; x < width; ++x) {
                bool isBlack = ((row[x / 8] >> (7 - (x % 8))) & 1) != 0;
                pDest[(size_t)y * width + x] = isBlack ? 0xFF000000u : 0xFFFFFFFFu;
            }
        }
    } else if (kind == '2') { // ASCII PGM
        for (size_t i = 0; i < total; ++i) {
            uint8_t g = scaleToByte(atoi(ReadPnmToken(file).c_str()));
            pDest[i] = 0xFF000000u | ((uint32_t)g << 16) | ((uint32_t)g << 8) | g;
        }
    } else if (kind == '3') { // ASCII PPM
        for (size_t i = 0; i < total; ++i) {
            uint8_t r = scaleToByte(atoi(ReadPnmToken(file).c_str()));
            uint8_t g = scaleToByte(atoi(ReadPnmToken(file).c_str()));
            uint8_t b = scaleToByte(atoi(ReadPnmToken(file).c_str()));
            pDest[i] = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        }
    } else { // P5, P6, P7 Binary (8-bit or 16-bit big-endian)
        int bps = (maxVal > 255) ? 2 : 1;
        size_t rowBytes = (size_t)width * depth * bps;
        std::vector<uint8_t> row(rowBytes);

        for (int y = 0; y < height; ++y) {
            file.read((char*)row.data(), rowBytes);
            if (file.gcount() <= 0) break;

            for (int x = 0; x < width; ++x) {
                auto sample = [&](int d) -> uint8_t {
                    size_t off = ((size_t)x * depth + d) * bps;
                    int val = (bps == 1) ? row[off] : (((int)row[off] << 8) | row[off + 1]);
                    return scaleToByte(val);
                };

                if (depth == 1) {
                    uint8_t g = sample(0);
                    pDest[(size_t)y * width + x] = 0xFF000000u | ((uint32_t)g << 16) | ((uint32_t)g << 8) | g;
                } else if (depth == 2) {
                    uint8_t g = sample(0);
                    uint8_t a = sample(1);
                    pDest[(size_t)y * width + x] = PremultiplyBGRA(g, g, g, a);
                } else if (depth == 3) {
                    uint8_t r = sample(0), g = sample(1), b = sample(2);
                    pDest[(size_t)y * width + x] = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
                } else {
                    uint8_t r = sample(0), g = sample(1), b = sample(2), a = sample(3);
                    pDest[(size_t)y * width + x] = PremultiplyBGRA(r, g, b, a);
                }
            }
        }
    }

    outW = width;
    outH = height;
    return hBmp;
}

// ============================================================================
// 7. 카메라 RAW 내장 고해상도 JPEG 프리뷰 추출 Fallback (MS Store 코덱 불필요)
// ============================================================================
static HBITMAP DecodeJpegBufferViaWIC(const uint8_t* data, size_t size, UINT& outW, UINT& outH, int* outOrientation) {
    if (!data || size < 128) return nullptr;

    HRESULT hrInit = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool shouldUninit = (hrInit == S_OK || hrInit == S_FALSE);

    HBITMAP hResult = nullptr;
    IWICImagingFactory* pFactory = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pFactory))) && pFactory) {
        IWICStream* pStream = nullptr;
        if (SUCCEEDED(pFactory->CreateStream(&pStream)) && pStream) {
            if (SUCCEEDED(pStream->InitializeFromMemory((BYTE*)data, (DWORD)size))) {
                IWICBitmapDecoder* pDecoder = nullptr;
                if (SUCCEEDED(pFactory->CreateDecoderFromStream(pStream, nullptr, WICDecodeMetadataCacheOnDemand, &pDecoder)) && pDecoder) {
                    IWICBitmapFrameDecode* pFrame = nullptr;
                    if (SUCCEEDED(pDecoder->GetFrame(0, &pFrame)) && pFrame) {
                        UINT w = 0, h = 0;
                        pFrame->GetSize(&w, &h);

                        if (outOrientation) {
                            IWICMetadataQueryReader* pQR = nullptr;
                            if (SUCCEEDED(pFrame->GetMetadataQueryReader(&pQR)) && pQR) {
                                PROPVARIANT pv;
                                PropVariantInit(&pv);
                                if (SUCCEEDED(pQR->GetMetadataByName(L"/app1/ifd/{ushort=274}", &pv))) {
                                    if (pv.vt == VT_UI2 && pv.uiVal >= 1 && pv.uiVal <= 8) {
                                        *outOrientation = (int)pv.uiVal;
                                    }
                                    PropVariantClear(&pv);
                                }
                                pQR->Release();
                            }
                        }

                        IWICFormatConverter* pConv = nullptr;
                        if (w > 0 && h > 0 && SUCCEEDED(pFactory->CreateFormatConverter(&pConv)) && pConv) {
                            if (SUCCEEDED(pConv->Initialize(pFrame, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0f, WICBitmapPaletteTypeCustom))) {
                                void* pBits = nullptr;
                                HBITMAP hBmp = Create32bppDIB(w, h, &pBits);
                                if (hBmp && pBits) {
                                    if (SUCCEEDED(pConv->CopyPixels(nullptr, w * 4, w * h * 4, (BYTE*)pBits))) {
                                        hResult = hBmp;
                                        outW = w;
                                        outH = h;
                                    } else {
                                        DeleteObject(hBmp);
                                    }
                                }
                            }
                            pConv->Release();
                        }
                        pFrame->Release();
                    }
                    pDecoder->Release();
                }
            }
            pStream->Release();
        }
        pFactory->Release();
    }

    if (shouldUninit) CoUninitialize();
    return hResult;
}

// JPEG 스트림의 실제 종료(EOI: FF D9) 탐색 (세그먼트 길이를 따라 스캔)
static size_t FindJpegStreamEnd(const uint8_t* buf, size_t len, size_t soiPos) {
    if (soiPos + 4 > len || buf[soiPos] != 0xFF || buf[soiPos + 1] != 0xD8) return 0;
    size_t pos = soiPos + 2;

    while (pos + 1 < len) {
        if (buf[pos] != 0xFF) return 0;
        while (pos < len && buf[pos] == 0xFF) pos++;
        if (pos >= len) return 0;

        uint8_t marker = buf[pos++];
        if (marker == 0x00) return 0;
        if (marker == 0xD9) return pos; // EOI
        if (marker == 0xD8 || (marker >= 0xD0 && marker <= 0xD7)) continue;

        if (pos + 2 > len) return 0;
        uint16_t segLen = ((uint16_t)buf[pos] << 8) | buf[pos + 1];
        if (segLen < 2 || pos + segLen > len) return 0;
        pos += segLen;

        if (marker == 0xDA) { // Start of Scan: 다음 FF D9 찾기
            while (pos + 1 < len) {
                if (buf[pos] == 0xFF) {
                    uint8_t next = buf[pos + 1];
                    if (next == 0xD9) return pos + 2;
                    if (next == 0x00 || (next >= 0xD0 && next <= 0xD7) || next == 0xFF) {
                        pos += 2;
                        continue;
                    }
                    // 리스타트/기타 마커면 스킵 후 계속 탐색
                    pos += 2;
                    continue;
                }
                pos++;
            }
            return len - soiPos;
        }
    }
    return 0;
}

HBITMAP CustomImageDecoders::DecodeRawPreview(const std::wstring& path, UINT& outW, UINT& outH, int* outOrientation) {
    outW = 0;
    outH = 0;
    if (outOrientation) *outOrientation = 1;

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return nullptr;
    std::streamsize fileSize = file.tellg();
    if (fileSize < 1024 || fileSize > 256LL * 1024LL * 1024LL) return nullptr;
    file.seekg(0, std::ios::beg);

    std::vector<uint8_t> buf((size_t)fileSize);
    file.read((char*)buf.data(), fileSize);
    if (file.gcount() != fileSize) return nullptr;

    // 1. Fujifilm RAF 전용 고속 오프셋 확인
    if (buf.size() >= 0x60 && memcmp(buf.data(), "FUJIFILMCCD-RAW", 15) == 0) {
        uint32_t jpgOff = ((uint32_t)buf[0x54] << 24) | ((uint32_t)buf[0x55] << 16) | ((uint32_t)buf[0x56] << 8) | buf[0x57];
        uint32_t jpgLen = ((uint32_t)buf[0x58] << 24) | ((uint32_t)buf[0x59] << 16) | ((uint32_t)buf[0x5A] << 8) | buf[0x5B];
        if ((size_t)jpgOff + jpgLen <= buf.size() && jpgLen > 256 && buf[jpgOff] == 0xFF && buf[jpgOff + 1] == 0xD8) {
            HBITMAP hBmp = DecodeJpegBufferViaWIC(&buf[jpgOff], jpgLen, outW, outH, outOrientation);
            if (hBmp) return hBmp;
        }
    }

    // 2. 범용 컨테이너 내 모든 JPEG 스트림 중 가장 큰 고해상도 프리뷰 추출
    // (ARW, CR2, CR3, NEF, RW2, PEF, ORF, SRW, DNG 전체 지원)
    struct JpegCandidate {
        size_t offset;
        size_t length;
    };
    std::vector<JpegCandidate> candidates;

    for (size_t i = 0; i + 4 < buf.size(); ++i) {
        if (buf[i] == 0xFF && buf[i + 1] == 0xD8 && buf[i + 2] == 0xFF) {
            uint8_t m3 = buf[i + 3];
            // 유효한 JPEG 헤더 시작 마커 (APP0..APPF, DQT, DHT, SOF0..2)
            if ((m3 >= 0xE0 && m3 <= 0xEF) || m3 == 0xDB || m3 == 0xC4 || m3 == 0xC0 || m3 == 0xC2) {
                size_t endPos = FindJpegStreamEnd(buf.data(), buf.size(), i);
                if (endPos > i + 1024) {
                    size_t jpgLen = endPos - i;
                    candidates.push_back({ i, jpgLen });
                    i = endPos - 1;
                }
            }
        }
    }

    // 크기가 큰 순서대로 정렬해 가장 고해상도 JPEG 프리뷰부터 디코딩 시도
    std::sort(candidates.begin(), candidates.end(), [](const JpegCandidate& a, const JpegCandidate& b) {
        return a.length > b.length;
    });

    for (const auto& cand : candidates) {
        HBITMAP hBmp = DecodeJpegBufferViaWIC(&buf[cand.offset], cand.length, outW, outH, outOrientation);
        if (hBmp && outW >= 160 && outH >= 120) {
            return hBmp;
        }
        if (hBmp) {
            DeleteObject(hBmp);
            outW = 0;
            outH = 0;
        }
    }

    // 크기가 작은 썸네일밖에 없었다면 그것이라도 반환
    if (!candidates.empty()) {
        return DecodeJpegBufferViaWIC(&buf[candidates[0].offset], candidates[0].length, outW, outH, outOrientation);
    }

    return nullptr;
}
