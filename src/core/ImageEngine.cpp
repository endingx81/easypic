#include "ImageEngine.h"
#include "FileList.h"
#include "CustomImageDecoders.h"

ImageEngine& ImageEngine::Instance() {
    static ImageEngine instance;
    return instance;
}

ImageEngine::ImageEngine() {
}

ImageEngine::~ImageEngine() {
    Shutdown();
}

bool ImageEngine::Initialize() {
    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&m_pWICFactory)
    );
    if (FAILED(hr) || !m_pWICFactory) {
        return false;
    }

    m_hQueueEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    m_stopThread = false;
    m_prefetchThread = std::thread(&ImageEngine::PrefetchWorkerLoop, this);

    return true;
}

void ImageEngine::Shutdown() {
    m_stopThread = true;
    if (m_hQueueEvent) {
        SetEvent(m_hQueueEvent);
    }
    if (m_prefetchThread.joinable()) {
        m_prefetchThread.join();
    }
    if (m_hQueueEvent) {
        CloseHandle(m_hQueueEvent);
        m_hQueueEvent = nullptr;
    }

    ClearCache();

    if (m_pWICFactory) {
        m_pWICFactory->Release();
        m_pWICFactory = nullptr;
    }
}

void ImageEngine::ClearCache() {
    std::lock_guard<std::mutex> lock(m_cacheLock);
    m_cache.clear();
    m_lruKeys.clear();
}

std::shared_ptr<LoadedImage> ImageEngine::LoadImageFile(const std::wstring& path) {
    // 1. 캐시 조회
    {
        std::lock_guard<std::mutex> lock(m_cacheLock);
        auto it = m_cache.find(path);
        if (it != m_cache.end()) {
            // LRU 업데이트
            auto pos = std::find(m_lruKeys.begin(), m_lruKeys.end(), path);
            if (pos != m_lruKeys.end()) {
                m_lruKeys.erase(pos);
            }
            m_lruKeys.push_back(path);
            return it->second;
        }
    }

    // 2. 캐시에 없으면 동기 디코딩
    auto img = DecodeFileInternal(path);
    if (img) {
        std::lock_guard<std::mutex> lock(m_cacheLock);
        if (m_lruKeys.size() >= MAX_CACHE_COUNT) {
            std::wstring oldest = m_lruKeys.front();
            m_lruKeys.erase(m_lruKeys.begin());
            m_cache.erase(oldest);
        }
        m_cache[path] = img;
        m_lruKeys.push_back(path);
    }

    return img;
}

void ImageEngine::RequestPrefetch(const std::vector<std::wstring>& paths) {
    if (paths.empty()) return;
    {
        std::lock_guard<std::mutex> lock(m_queueLock);
        m_prefetchQueue = paths;
    }
    if (m_hQueueEvent) {
        SetEvent(m_hQueueEvent);
    }
}

void ImageEngine::PrefetchWorkerLoop() {
    // COM 멀티스레드 초기화
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    while (!m_stopThread) {
        WaitForSingleObject(m_hQueueEvent, 200);
        if (m_stopThread) break;

        std::vector<std::wstring> localQueue;
        {
            std::lock_guard<std::mutex> lock(m_queueLock);
            localQueue = m_prefetchQueue;
            m_prefetchQueue.clear();
        }

        for (const auto& path : localQueue) {
            if (m_stopThread) break;

            // 이미 캐시에 있는지 확인
            {
                std::lock_guard<std::mutex> lock(m_cacheLock);
                if (m_cache.find(path) != m_cache.end()) {
                    continue;
                }
            }

            auto img = DecodeFileInternal(path);
            if (img && !m_stopThread) {
                std::lock_guard<std::mutex> lock(m_cacheLock);
                if (m_cache.find(path) == m_cache.end()) {
                    if (m_lruKeys.size() >= MAX_CACHE_COUNT) {
                        std::wstring oldest = m_lruKeys.front();
                        m_lruKeys.erase(m_lruKeys.begin());
                        m_cache.erase(oldest);
                    }
                    m_cache[path] = img;
                    m_lruKeys.push_back(path);
                }
            }
        }
    }

    CoUninitialize();
}

static bool CheckAlpha(HBITMAP hBmp, UINT width, UINT height, bool& outHasAlpha) {
    outHasAlpha = false;
    if (!hBmp || width == 0 || height == 0) return false;

    DIBSECTION ds;
    if (GetObjectW(hBmp, sizeof(ds), &ds) == 0 || !ds.dsBm.bmBits) return false;

    const uint32_t* p = (const uint32_t*)ds.dsBm.bmBits;
    size_t count = (size_t)width * height;
    bool anyTransparent = false;
    bool anyOpaque = false;

    for (size_t i = 0; i < count; ++i) {
        uint8_t a = (uint8_t)(p[i] >> 24);
        if (a < 255) {
            anyTransparent = true;
        }
        if (a > 0) {
            anyOpaque = true;
        }
        if (anyTransparent && anyOpaque) {
            outHasAlpha = true;
            return true;
        }
    }

    if (anyTransparent && !anyOpaque) {
        uint32_t* pMutable = (uint32_t*)ds.dsBm.bmBits;
        for (size_t i = 0; i < count; ++i) {
            pMutable[i] |= 0xFF000000;
        }
        outHasAlpha = false;
        return true;
    }

    outHasAlpha = anyTransparent;
    return true;
}

static HBITMAP CreateHBITMAPFromWIC(IWICImagingFactory* pFactory, IWICBitmapSource* pSource, UINT width, UINT height, bool& outHasAlpha) {
    outHasAlpha = false;
    IWICFormatConverter* pConverter = nullptr;
    HRESULT hr = pFactory->CreateFormatConverter(&pConverter);
    if (FAILED(hr)) return nullptr;

    hr = pConverter->Initialize(
        pSource,
        GUID_WICPixelFormat32bppPBGRA,
        WICBitmapDitherTypeNone,
        nullptr,
        0.0f,
        WICBitmapPaletteTypeCustom
    );
    if (FAILED(hr)) {
        hr = pConverter->Initialize(
            pSource,
            GUID_WICPixelFormat32bppBGRA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0f,
            WICBitmapPaletteTypeCustom
        );
        if (FAILED(hr)) {
            pConverter->Release();
            return nullptr;
        }
    }

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = (LONG)width;
    bmi.bmiHeader.biHeight = -(LONG)height; // Top-down DIB
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* pPixels = nullptr;
    HDC hdcScreen = GetDC(nullptr);
    HBITMAP hBitmap = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, &pPixels, nullptr, 0);
    ReleaseDC(nullptr, hdcScreen);

    if (hBitmap && pPixels) {
        UINT stride = width * 4;
        UINT bufferSize = stride * height;
        hr = pConverter->CopyPixels(nullptr, stride, bufferSize, (BYTE*)pPixels);
        if (FAILED(hr)) {
            DeleteObject(hBitmap);
            hBitmap = nullptr;
        } else {
            CheckAlpha(hBitmap, width, height, outHasAlpha);
        }
    }

    pConverter->Release();
    return hBitmap;
}

// WIC FlipRotator 버그를 원천 회피하는 고속 안전 픽셀 회전 엔진 (0.005초 내 완료)
static HBITMAP ApplyOrientationDirect(HBITMAP hSrc, UINT srcW, UINT srcH, int orientation, UINT& outW, UINT& outH) {
    if (!hSrc || orientation <= 1) {
        outW = srcW;
        outH = srcH;
        return hSrc;
    }

    DIBSECTION ds;
    if (GetObjectW(hSrc, sizeof(ds), &ds) == 0 || !ds.dsBm.bmBits) {
        outW = srcW;
        outH = srcH;
        return hSrc;
    }

    const uint32_t* src = (const uint32_t*)ds.dsBm.bmBits;

    UINT dstW = srcW;
    UINT dstH = srcH;
    if (orientation == 5 || orientation == 6 || orientation == 7 || orientation == 8) {
        dstW = srcH;
        dstH = srcW;
    }

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = (LONG)dstW;
    bmi.bmiHeader.biHeight = -(LONG)dstH;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* pDstBits = nullptr;
    HDC hdcScreen = GetDC(nullptr);
    HBITMAP hDst = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, &pDstBits, nullptr, 0);
    ReleaseDC(nullptr, hdcScreen);

    if (!hDst || !pDstBits) {
        outW = srcW;
        outH = srcH;
        return hSrc;
    }

    uint32_t* dst = (uint32_t*)pDstBits;

    for (UINT y = 0; y < srcH; ++y) {
        for (UINT x = 0; x < srcW; ++x) {
            uint32_t p = src[y * srcW + x];
            UINT dx = x, dy = y;

            switch (orientation) {
            case 2: // Flip H
                dx = srcW - 1 - x;
                dy = y;
                break;
            case 3: // 180
                dx = srcW - 1 - x;
                dy = srcH - 1 - y;
                break;
            case 4: // Flip V
                dx = x;
                dy = srcH - 1 - y;
                break;
            case 5: // Transpose
                dx = y;
                dy = x;
                break;
            case 6: // 90 CW (Galaxy 세로 사진 등)
                dx = srcH - 1 - y;
                dy = x;
                break;
            case 7: // Transverse
                dx = srcH - 1 - y;
                dy = srcW - 1 - x;
                break;
            case 8: // 270 CW (90 CCW)
                dx = y;
                dy = srcW - 1 - x;
                break;
            }

            dst[dy * dstW + dx] = p;
        }
    }

    DeleteObject(hSrc);
    outW = dstW;
    outH = dstH;
    return hDst;
}

std::shared_ptr<LoadedImage> ImageEngine::DecodeFileInternal(const std::wstring& path) {
    std::lock_guard<std::mutex> lock(m_decodeLock);
    LogDebug(L"[ImageEngine::DecodeFileInternal] enter: %s", path.c_str());
    if (path.empty()) return nullptr;

    // 1. 동영상 및 미디어 파일 멈춤 원천 차단 (0ms 방어)
    if (FileList::IsMediaOrVideoExtension(path)) {
        LogDebug(L"[ImageEngine::DecodeFileInternal] Video skipped");
        return nullptr;
    }

    // 2. TGA, PSD, HDR, DDS, PCX, PNM 등 WIC 비표준 고성능 포맷 자체 디코딩
    if (CustomImageDecoders::IsCustomFormat(path)) {
        LogDebug(L"[ImageEngine::DecodeFileInternal] Custom format");
        UINT custW = 0, custH = 0;
        HBITMAP hCustBmp = CustomImageDecoders::Decode(path, custW, custH);
        if (hCustBmp) {
            auto loaded = std::make_shared<LoadedImage>();
            loaded->filePath = path;
            loaded->totalWidth = custW;
            loaded->totalHeight = custH;
            loaded->isAnimated = false;

            WIN32_FILE_ATTRIBUTE_DATA fad;
            if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
                LARGE_INTEGER li;
                li.LowPart = fad.nFileSizeLow;
                li.HighPart = fad.nFileSizeHigh;
                loaded->fileSize = li.QuadPart;
            }

            LPCWSTR ext = PathFindExtensionW(path.c_str());
            if (ext) {
                loaded->fileType = ext;
                std::transform(loaded->fileType.begin(), loaded->fileType.end(), loaded->fileType.begin(), ::towupper);
            }

            ImageFrame f;
            f.hBitmap = hCustBmp;
            f.width = custW;
            f.height = custH;
            f.delayMs = 100;
            CheckAlpha(hCustBmp, custW, custH, f.hasAlpha);
            loaded->frames.push_back(f);
            return loaded;
        }
    }

    if (!m_pWICFactory) {
        LogDebug(L"[ImageEngine::DecodeFileInternal] m_pWICFactory is null!");
        return nullptr;
    }

    LogDebug(L"[ImageEngine::DecodeFileInternal] CreateDecoderFromFilename calling...");
    IWICBitmapDecoder* pDecoder = nullptr;
    HRESULT hr = m_pWICFactory->CreateDecoderFromFilename(
        path.c_str(),
        nullptr,
        GENERIC_READ,
        WICDecodeMetadataCacheOnDemand,
        &pDecoder
    );
    LogDebug(L"[ImageEngine::DecodeFileInternal] CreateDecoderFromFilename returned hr=0x%08X", hr);
    if (FAILED(hr) || !pDecoder) {
        UINT custW = 0, custH = 0;
        HBITMAP hCustBmp = CustomImageDecoders::Decode(path, custW, custH);
        if (hCustBmp) {
            auto loaded = std::make_shared<LoadedImage>();
            loaded->filePath = path;
            loaded->totalWidth = custW;
            loaded->totalHeight = custH;
            loaded->isAnimated = false;
            ImageFrame f;
            f.hBitmap = hCustBmp;
            f.width = custW;
            f.height = custH;
            f.delayMs = 100;
            CheckAlpha(hCustBmp, custW, custH, f.hasAlpha);
            loaded->frames.push_back(f);
            return loaded;
        }
        return nullptr;
    }

    UINT frameCount = 0;
    pDecoder->GetFrameCount(&frameCount);
    if (frameCount == 0) {
        pDecoder->Release();
        return nullptr;
    }

    auto loaded = std::make_shared<LoadedImage>();
    loaded->filePath = path;

    // 파일 크기 구하기
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
        LARGE_INTEGER li;
        li.LowPart = fad.nFileSizeLow;
        li.HighPart = fad.nFileSizeHigh;
        loaded->fileSize = li.QuadPart;
    }

    // 파일 확장자 구하기
    LPCWSTR ext = PathFindExtensionW(path.c_str());
    if (ext) {
        loaded->fileType = ext;
        std::transform(loaded->fileType.begin(), loaded->fileType.end(), loaded->fileType.begin(), ::towupper);
    }

    // 프레임 디코딩
    // GIF 등 멀티프레임 애니메이션 처리 (단, 프레임이 너무 많을 경우 최대 300프레임 제한)
    bool isIco = (loaded->fileType == L".ICO" || loaded->fileType == L".CUR");
    UINT maxFramesToLoad = (frameCount > 1) ? std::min(frameCount, 300u) : 1u;
    loaded->isAnimated = (frameCount > 1) && !isIco;
    loaded->isIconMultiFrame = isIco && (frameCount > 1);

    for (UINT i = 0; i < maxFramesToLoad; ++i) {
        IWICBitmapFrameDecode* pFrame = nullptr;
        hr = pDecoder->GetFrame(i, &pFrame);
        if (FAILED(hr) || !pFrame) continue;

        UINT w = 0, h = 0;
        pFrame->GetSize(&w, &h);
        if (w == 0 || h == 0) {
            pFrame->Release();
            continue;
        }

        if (i == 0) {
            loaded->totalWidth = w;
            loaded->totalHeight = h;

            // EXIF Orientation 확인
            IWICMetadataQueryReader* pQueryReader = nullptr;
            if (SUCCEEDED(pFrame->GetMetadataQueryReader(&pQueryReader)) && pQueryReader) {
                PROPVARIANT pv;
                PropVariantInit(&pv);
                if (SUCCEEDED(pQueryReader->GetMetadataByName(L"/app1/ifd/{ushort=274}", &pv))) {
                    if (pv.vt == VT_UI2) {
                        loaded->orientation = pv.uiVal;
                    }
                    PropVariantClear(&pv);
                }
                pQueryReader->Release();
            }
        }

        LogDebug(L"[ImageEngine::DecodeFileInternal] Frame[%u] size: %u x %u, orientation: %d", i, w, h, loaded->orientation);

        // 1. WIC를 통해 원본 프레임을 32bpp DIBSection으로 초고속 디코딩 (0ms)
        bool frameHasAlpha = false;
        HBITMAP hBmp = CreateHBITMAPFromWIC(m_pWICFactory, pFrame, w, h, frameHasAlpha);
        LogDebug(L"[ImageEngine::DecodeFileInternal] CreateHBITMAPFromWIC returned hBmp=%p, hasAlpha=%d", hBmp, frameHasAlpha);

        // 2. EXIF 자동 회전 적용 (옵션 활성화 및 Orientation > 1인 경우 안전한 순수 RAM 메모리 전치 연산)
        if (m_autoRotate && hBmp && i == 0 && loaded->orientation > 1) {
            LogDebug(L"[ImageEngine::DecodeFileInternal] Applying fast memory rotation for orientation %d...", loaded->orientation);
            hBmp = ApplyOrientationDirect(hBmp, w, h, loaded->orientation, w, h);
            loaded->totalWidth = w;
            loaded->totalHeight = h;
            LogDebug(L"[ImageEngine::DecodeFileInternal] Memory rotation done! new size: %u x %u", w, h);
        }

        if (hBmp) {
            ImageFrame f;
            f.hBitmap = hBmp;
            f.width = w;
            f.height = h;
            f.hasAlpha = frameHasAlpha;

            // 프레임 딜레이 (애니메이션 GIF)
            f.delayMs = 100;
            IWICMetadataQueryReader* pFrameQuery = nullptr;
            if (SUCCEEDED(pFrame->GetMetadataQueryReader(&pFrameQuery)) && pFrameQuery) {
                PROPVARIANT pvDelay;
                PropVariantInit(&pvDelay);
                if (SUCCEEDED(pFrameQuery->GetMetadataByName(L"/grctlext/Delay", &pvDelay))) {
                    if (pvDelay.vt == VT_UI2 && pvDelay.uiVal > 0) {
                        f.delayMs = pvDelay.uiVal * 10;
                    }
                    PropVariantClear(&pvDelay);
                }
                pFrameQuery->Release();
            }

            loaded->frames.push_back(f);
        }

        pFrame->Release();
    }

    pDecoder->Release();

    if (loaded->frames.empty()) {
        return nullptr;
    }

    // 멀티 해상도 아이콘인 경우 큰 해상도부터 내림차순 정렬
    if (loaded->isIconMultiFrame && loaded->frames.size() > 1) {
        std::sort(loaded->frames.begin(), loaded->frames.end(), [](const ImageFrame& a, const ImageFrame& b) {
            return (a.width * a.height) > (b.width * b.height);
        });
        loaded->totalWidth = loaded->frames[0].width;
        loaded->totalHeight = loaded->frames[0].height;
    }

    return loaded;
}
