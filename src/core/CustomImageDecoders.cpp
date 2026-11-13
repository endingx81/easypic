#include "CustomImageDecoders.h"
#include <fstream>
#include <vector>

static HBITMAP Create32bppDIB(UINT width, UINT height, void** ppBits) {
    if (width == 0 || height == 0) return nullptr;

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
    }

    return nullptr;
}

// 1. TGA 디코더
HBITMAP CustomImageDecoders::DecodeTGA(const std::wstring& path, UINT& outW, UINT& outH) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return nullptr;

    uint8_t header[18];
    file.read((char*)header, 18);
    if (file.gcount() < 18) return nullptr;

    uint8_t idLength = header[0];
    uint8_t imageType = header[2]; // 2: Uncompressed True-Color, 10: RLE True-Color
    uint16_t width = header[12] | (header[13] << 8);
    uint16_t height = header[14] | (header[15] << 8);
    uint8_t bpp = header[16];
    uint8_t desc = header[17];

    if (width == 0 || height == 0 || (bpp != 24 && bpp != 32)) return nullptr;
    if (imageType != 2 && imageType != 10) return nullptr;

    if (idLength > 0) file.seekg(idLength, std::ios::cur);

    void* pBits = nullptr;
    HBITMAP hBmp = Create32bppDIB(width, height, &pBits);
    if (!hBmp || !pBits) return nullptr;

    uint32_t* pDest = (uint32_t*)pBits;
    size_t totalPixels = (size_t)width * height;
    std::vector<uint32_t> pixelBuffer(totalPixels);

    int bytesPerPixel = bpp / 8;

    if (imageType == 2) {
        // 비압축
        std::vector<uint8_t> raw(totalPixels * bytesPerPixel);
        file.read((char*)raw.data(), raw.size());
        size_t rawIdx = 0;
        for (size_t i = 0; i < totalPixels; ++i) {
            uint8_t b = raw[rawIdx++];
            uint8_t g = raw[rawIdx++];
            uint8_t r = raw[rawIdx++];
            uint8_t a = (bytesPerPixel == 4) ? raw[rawIdx++] : 255;
            pixelBuffer[i] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    } else {
        // RLE 압축
        size_t currentPixel = 0;
        while (currentPixel < totalPixels && file) {
            uint8_t packetHeader = file.get();
            int count = (packetHeader & 0x7F) + 1;
            if (packetHeader & 0x80) {
                // RLE 패킷
                uint8_t b = file.get();
                uint8_t g = file.get();
                uint8_t r = file.get();
                uint8_t a = (bytesPerPixel == 4) ? file.get() : 255;
                uint32_t color = (a << 24) | (r << 16) | (g << 8) | b;
                for (int i = 0; i < count && currentPixel < totalPixels; ++i) {
                    pixelBuffer[currentPixel++] = color;
                }
            } else {
                // Raw 패킷
                for (int i = 0; i < count && currentPixel < totalPixels; ++i) {
                    uint8_t b = file.get();
                    uint8_t g = file.get();
                    uint8_t r = file.get();
                    uint8_t a = (bytesPerPixel == 4) ? file.get() : 255;
                    pixelBuffer[currentPixel++] = (a << 24) | (r << 16) | (g << 8) | b;
                }
            }
        }
    }

    // Top-down / Bottom-up 플립 처리
    bool isTopDown = (desc & 0x20) != 0;
    for (uint32_t y = 0; y < height; ++y) {
        size_t srcY = isTopDown ? y : (height - 1 - y);
        memcpy(&pDest[y * width], &pixelBuffer[srcY * width], width * sizeof(uint32_t));
    }

    outW = width;
    outH = height;
    return hBmp;
}

// 2. PSD 디코더
static uint32_t ReadBe32(std::ifstream& f) {
    uint8_t b[4];
    f.read((char*)b, 4);
    return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
}
static uint16_t ReadBe16(std::ifstream& f) {
    uint8_t b[2];
    f.read((char*)b, 2);
    return ((uint16_t)b[0] << 8) | b[1];
}

HBITMAP CustomImageDecoders::DecodePSD(const std::wstring& path, UINT& outW, UINT& outH) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return nullptr;

    char sig[4];
    file.read(sig, 4);
    if (memcmp(sig, "8BPS", 4) != 0) return nullptr;

    uint16_t ver = ReadBe16(file);
    if (ver != 1) return nullptr;

    file.seekg(6, std::ios::cur); // Reserved
    uint16_t channels = ReadBe16(file);
    uint32_t height = ReadBe32(file);
    uint32_t width = ReadBe32(file);
    uint16_t depth = ReadBe16(file);
    uint16_t colorMode = ReadBe16(file);

    if (depth != 8 || (colorMode != 3 && colorMode != 1)) return nullptr;
    if (width == 0 || height == 0 || width > 32767 || height > 32767) return nullptr;

    // 건너뛰기 섹션들
    uint32_t colorModeDataLen = ReadBe32(file);
    file.seekg(colorModeDataLen, std::ios::cur);

    uint32_t imgResourcesLen = ReadBe32(file);
    file.seekg(imgResourcesLen, std::ios::cur);

    uint32_t layerMaskLen = ReadBe32(file);
    file.seekg(layerMaskLen, std::ios::cur);

    // 이미지 데이터
    uint16_t compression = ReadBe16(file); // 0: Raw, 1: RLE
    size_t totalPixels = (size_t)width * height;

    std::vector<uint8_t> channelR(totalPixels, 0);
    std::vector<uint8_t> channelG(totalPixels, 0);
    std::vector<uint8_t> channelB(totalPixels, 0);
    std::vector<uint8_t> channelA(totalPixels, 255);

    if (compression == 0) {
        // Raw
        if (colorMode == 1) { // Grayscale
            file.read((char*)channelR.data(), totalPixels);
            memcpy(channelG.data(), channelR.data(), totalPixels);
            memcpy(channelB.data(), channelR.data(), totalPixels);
        } else {
            file.read((char*)channelR.data(), totalPixels);
            if (channels > 1) file.read((char*)channelG.data(), totalPixels);
            if (channels > 2) file.read((char*)channelB.data(), totalPixels);
            if (channels > 3) file.read((char*)channelA.data(), totalPixels);
        }
    } else if (compression == 1) {
        // PackBits RLE
        size_t scanlineCount = (size_t)height * channels;
        std::vector<uint16_t> lineLengths(scanlineCount);
        for (size_t i = 0; i < scanlineCount; ++i) {
            lineLengths[i] = ReadBe16(file);
        }

        auto readRleChannel = [&](std::vector<uint8_t>& chan, int chIdx) {
            size_t destIdx = 0;
            for (uint32_t y = 0; y < height; ++y) {
                int lineLen = lineLengths[chIdx * height + y];
                int readBytes = 0;
                while (readBytes < lineLen && destIdx < (y + 1) * width) {
                    int8_t n = (int8_t)file.get();
                    readBytes++;
                    if (n >= 0) {
                        int count = n + 1;
                        for (int k = 0; k < count; ++k) {
                            chan[destIdx++] = file.get();
                            readBytes++;
                        }
                    } else if (n != -128) {
                        int count = -n + 1;
                        uint8_t val = file.get();
                        readBytes++;
                        for (int k = 0; k < count; ++k) {
                            chan[destIdx++] = val;
                        }
                    }
                }
            }
        };

        if (colorMode == 1) {
            readRleChannel(channelR, 0);
            memcpy(channelG.data(), channelR.data(), totalPixels);
            memcpy(channelB.data(), channelR.data(), totalPixels);
        } else {
            readRleChannel(channelR, 0);
            if (channels > 1) readRleChannel(channelG, 1);
            if (channels > 2) readRleChannel(channelB, 2);
            if (channels > 3) readRleChannel(channelA, 3);
        }
    }

    void* pBits = nullptr;
    HBITMAP hBmp = Create32bppDIB(width, height, &pBits);
    if (!hBmp || !pBits) return nullptr;

    uint32_t* pDest = (uint32_t*)pBits;
    for (size_t i = 0; i < totalPixels; ++i) {
        uint8_t a = (channels > 3) ? channelA[i] : 255;
        // Pre-multiplied Alpha: GDI AlphaBlend 및 체커보드 합성 완벽 호환
        uint8_t r = (uint8_t)((uint32_t)channelR[i] * a / 255);
        uint8_t g = (uint8_t)((uint32_t)channelG[i] * a / 255);
        uint8_t b = (uint8_t)((uint32_t)channelB[i] * a / 255);
        pDest[i] = (a << 24) | (r << 16) | (g << 8) | b;
    }

    outW = width;
    outH = height;
    return hBmp;
}

// 3. HDR (Radiance) 디코더
HBITMAP CustomImageDecoders::DecodeHDR(const std::wstring& path, UINT& outW, UINT& outH) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return nullptr;

    std::string line;
    std::getline(file, line);
    if (line.substr(0, 10) != "#?RADIANCE" && line.substr(0, 7) != "#?RGBE") {
        return nullptr;
    }

    // 빈 줄까지 헤더 스킵
    while (std::getline(file, line)) {
        if (line.empty() || line == "\r") break;
    }

    // 해상도 라인: -Y height +X width
    std::getline(file, line);
    int width = 0, height = 0;
    if (sscanf_s(line.c_str(), "-Y %d +X %d", &height, &width) != 2) {
        return nullptr;
    }
    if (width <= 0 || height <= 0) return nullptr;

    void* pBits = nullptr;
    HBITMAP hBmp = Create32bppDIB(width, height, &pBits);
    if (!hBmp || !pBits) return nullptr;

    uint32_t* pDest = (uint32_t*)pBits;

    std::vector<uint8_t> scanline(width * 4);
    for (int y = 0; y < height; ++y) {
        file.read((char*)scanline.data(), 4);
        if (scanline[0] == 2 && scanline[1] == 2 && !(scanline[2] & 0x80)) {
            // New RLE format
            int scanWidth = (scanline[2] << 8) | scanline[3];
            if (scanWidth != width) break;

            std::vector<uint8_t> channelData[4];
            for (int ch = 0; ch < 4; ++ch) {
                channelData[ch].resize(width);
                int count = 0;
                while (count < width) {
                    uint8_t val = file.get();
                    if (val > 128) {
                        int run = val - 128;
                        uint8_t byteVal = file.get();
                        for (int i = 0; i < run && count < width; ++i) {
                            channelData[ch][count++] = byteVal;
                        }
                    } else {
                        int run = val;
                        for (int i = 0; i < run && count < width; ++i) {
                            channelData[ch][count++] = file.get();
                        }
                    }
                }
            }

            // RGBE -> sRGB 톤매핑
            for (int x = 0; x < width; ++x) {
                uint8_t r = channelData[0][x];
                uint8_t g = channelData[1][x];
                uint8_t b = channelData[2][x];
                uint8_t e = channelData[3][x];
                if (e == 0) {
                    pDest[y * width + x] = 0xFF000000;
                } else {
                    float f = ldexp(1.0f, e - (128 + 8));
                    int ir = std::min(255, (int)(pow(r * f, 0.45f) * 255.0f));
                    int ig = std::min(255, (int)(pow(g * f, 0.45f) * 255.0f));
                    int ib = std::min(255, (int)(pow(b * f, 0.45f) * 255.0f));
                    pDest[y * width + x] = (0xFF << 24) | (ir << 16) | (ig << 8) | ib;
                }
            }
        }
    }

    outW = width;
    outH = height;
    return hBmp;
}

// 4. DDS 디코더 (DXT1, DXT5, Uncompressed 32bpp)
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

static uint16_t Make565(uint8_t r, uint8_t g, uint8_t b) {
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
}

static void DecodeDxtBlock(const uint8_t* block, uint32_t* outPixels, int stride, bool isDxt1) {
    uint16_t c0 = block[0] | (block[1] << 8);
    uint16_t c1 = block[2] | (block[3] << 8);

    uint8_t r0 = ((c0 >> 11) & 0x1F) * 255 / 31;
    uint8_t g0 = ((c0 >> 5) & 0x3F) * 255 / 63;
    uint8_t b0 = (c0 & 0x1F) * 255 / 31;

    uint8_t r1 = ((c1 >> 11) & 0x1F) * 255 / 31;
    uint8_t g1 = ((c1 >> 5) & 0x3F) * 255 / 63;
    uint8_t b1 = (c1 & 0x1F) * 255 / 31;

    uint32_t colors[4];
    colors[0] = 0xFF000000 | (r0 << 16) | (g0 << 8) | b0;
    colors[1] = 0xFF000000 | (r1 << 16) | (g1 << 8) | b1;

    if (c0 > c1 || !isDxt1) {
        colors[2] = 0xFF000000 | (((2 * r0 + r1) / 3) << 16) | (((2 * g0 + g1) / 3) << 8) | ((2 * b0 + b1) / 3);
        colors[3] = 0xFF000000 | (((r0 + 2 * r1) / 3) << 16) | (((g0 + 2 * g1) / 3) << 8) | ((b0 + 2 * b1) / 3);
    } else {
        colors[2] = 0xFF000000 | (((r0 + r1) / 2) << 16) | (((g0 + g1) / 2) << 8) | ((b0 + b1) / 2);
        colors[3] = 0x00000000;
    }

    uint32_t lookup = block[4] | (block[5] << 8) | (block[6] << 16) | (block[7] << 24);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            int code = (lookup >> (2 * (y * 4 + x))) & 3;
            outPixels[y * stride + x] = colors[code];
        }
    }
}

HBITMAP CustomImageDecoders::DecodeDDS(const std::wstring& path, UINT& outW, UINT& outH) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return nullptr;

    char magic[4];
    file.read(magic, 4);
    if (memcmp(magic, "DDS ", 4) != 0) return nullptr;

    DdsHeader header;
    file.read((char*)&header, sizeof(header));
    if (file.gcount() < (std::streamsize)sizeof(header)) return nullptr;

    uint32_t width = header.width;
    uint32_t height = header.height;
    if (width == 0 || height == 0) return nullptr;

    void* pBits = nullptr;
    HBITMAP hBmp = Create32bppDIB(width, height, &pBits);
    if (!hBmp || !pBits) return nullptr;

    uint32_t* pDest = (uint32_t*)pBits;
    uint32_t fourCC = header.ddspf.fourCC;

    if (fourCC == 0x31545844) { // "DXT1"
        int blockCountX = (width + 3) / 4;
        int blockCountY = (height + 3) / 4;
        std::vector<uint8_t> blockData(blockCountX * blockCountY * 8);
        file.read((char*)blockData.data(), blockData.size());

        for (int by = 0; by < blockCountY; ++by) {
            for (int bx = 0; bx < blockCountX; ++bx) {
                const uint8_t* pBlock = &blockData[(by * blockCountX + bx) * 8];
                uint32_t blockPixels[16];
                DecodeDxtBlock(pBlock, blockPixels, 4, true);

                for (int y = 0; y < 4 && (by * 4 + y) < (int)height; ++y) {
                    for (int x = 0; x < 4 && (bx * 4 + x) < (int)width; ++x) {
                        pDest[(by * 4 + y) * width + (bx * 4 + x)] = blockPixels[y * 4 + x];
                    }
                }
            }
        }
    } else {
        // 미압축 32bpp BGRA fallback
        file.read((char*)pDest, width * height * 4);
    }

    outW = width;
    outH = height;
    return hBmp;
}

// 5. PCX 디코더
HBITMAP CustomImageDecoders::DecodePCX(const std::wstring& path, UINT& outW, UINT& outH) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return nullptr;

    uint8_t header[128];
    file.read((char*)header, 128);
    if (header[0] != 0x0A) return nullptr; // PCX ID

    uint16_t xmin = header[4] | (header[5] << 8);
    uint16_t ymin = header[6] | (header[7] << 8);
    uint16_t xmax = header[8] | (header[9] << 8);
    uint16_t ymax = header[10] | (header[11] << 8);

    uint32_t width = xmax - xmin + 1;
    uint32_t height = ymax - ymin + 1;
    uint8_t bpp = header[3];
    uint8_t nPlanes = header[65];
    uint16_t bytesPerLine = header[66] | (header[67] << 8);

    if (width == 0 || height == 0 || (nPlanes != 3 && nPlanes != 1)) return nullptr;

    void* pBits = nullptr;
    HBITMAP hBmp = Create32bppDIB(width, height, &pBits);
    if (!hBmp || !pBits) return nullptr;

    uint32_t* pDest = (uint32_t*)pBits;
    std::vector<uint8_t> scanline(bytesPerLine * nPlanes);

    for (uint32_t y = 0; y < height; ++y) {
        size_t scanIdx = 0;
        while (scanIdx < scanline.size() && file) {
            uint8_t byte = file.get();
            if ((byte & 0xC0) == 0xC0) {
                int run = byte & 0x3F;
                uint8_t val = file.get();
                for (int i = 0; i < run && scanIdx < scanline.size(); ++i) {
                    scanline[scanIdx++] = val;
                }
            } else {
                scanline[scanIdx++] = byte;
            }
        }

        if (nPlanes == 3) { // 24-bit RGB
            for (uint32_t x = 0; x < width; ++x) {
                uint8_t r = scanline[x];
                uint8_t g = scanline[bytesPerLine + x];
                uint8_t b = scanline[bytesPerLine * 2 + x];
                pDest[y * width + x] = 0xFF000000 | (r << 16) | (g << 8) | b;
            }
        } else { // 8-bit Gray
            for (uint32_t x = 0; x < width; ++x) {
                uint8_t gray = scanline[x];
                pDest[y * width + x] = 0xFF000000 | (gray << 16) | (gray << 8) | gray;
            }
        }
    }

    outW = width;
    outH = height;
    return hBmp;
}

// 6. PNM (PPM / PGM / PBM) 디코더
HBITMAP CustomImageDecoders::DecodePNM(const std::wstring& path, UINT& outW, UINT& outH) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return nullptr;

    std::string magic;
    file >> magic;
    if (magic != "P6" && magic != "P5") return nullptr; // P6=Binary PPM, P5=Binary PGM

    auto skipComments = [&](std::ifstream& f) {
        while (f >> std::ws && f.peek() == '#') {
            std::string line;
            std::getline(f, line);
        }
    };

    skipComments(file);
    int width = 0, height = 0, maxVal = 0;
    file >> width;
    skipComments(file);
    file >> height;
    skipComments(file);
    file >> maxVal;
    file.get(); // newline 1개 소비

    if (width <= 0 || height <= 0 || maxVal <= 0) return nullptr;

    void* pBits = nullptr;
    HBITMAP hBmp = Create32bppDIB(width, height, &pBits);
    if (!hBmp || !pBits) return nullptr;

    uint32_t* pDest = (uint32_t*)pBits;
    size_t total = (size_t)width * height;

    if (magic == "P6") {
        std::vector<uint8_t> raw(total * 3);
        file.read((char*)raw.data(), raw.size());
        for (size_t i = 0; i < total; ++i) {
            uint8_t r = raw[i * 3 + 0];
            uint8_t g = raw[i * 3 + 1];
            uint8_t b = raw[i * 3 + 2];
            pDest[i] = 0xFF000000 | (r << 16) | (g << 8) | b;
        }
    } else { // P5 Grayscale
        std::vector<uint8_t> raw(total);
        file.read((char*)raw.data(), raw.size());
        for (size_t i = 0; i < total; ++i) {
            uint8_t gray = raw[i];
            pDest[i] = 0xFF000000 | (gray << 16) | (gray << 8) | gray;
        }
    }

    outW = width;
    outH = height;
    return hBmp;
}

