#include "ImageEngine.h"
#include "FileList.h"
#include "CustomImageDecoders.h"
#include "ExtraCodecDecoders.h"
#include "miniz.h"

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
    m_cancelCurrentPrefetch = false;
    m_prefetchThread = std::thread(&ImageEngine::PrefetchWorkerLoop, this);

    return true;
}

void ImageEngine::Shutdown() {
    m_stopThread = true;
    m_cancelCurrentPrefetch = true;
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
    if (path.empty()) return nullptr;

    // 1. 캐시 조회 (0ms)
    {
        std::lock_guard<std::mutex> lock(m_cacheLock);
        auto it = m_cache.find(path);
        if (it != m_cache.end()) {
            auto pos = std::find(m_lruKeys.begin(), m_lruKeys.end(), path);
            if (pos != m_lruKeys.end()) {
                m_lruKeys.erase(pos);
            }
            m_lruKeys.push_back(path);
            return it->second;
        }
    }

    // 2. 캐시에 없으면 메인 스레드 전용 WIC Factory로 즉각 동기 디코딩 (논블로킹)
    auto img = DecodeFileInternal(path, m_pWICFactory);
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

std::shared_ptr<LoadedImage> ImageEngine::LoadItem(const FileItem& item) {
    if (item.isFromArchive) {
        return LoadFromZip(item.filePath, item.archiveEntryIndex, item.displayName, item.fileSize);
    } else {
        return LoadImageFile(item.filePath);
    }
}

std::shared_ptr<LoadedImage> ImageEngine::LoadFromZip(const std::wstring& zipPath, int entryIndex, const std::wstring& innerName, ULONGLONG uncompSize) {
    std::wstring cacheKey = zipPath + L"#" + std::to_wstring(entryIndex);

    // 1. 캐시 조회
    {
        std::lock_guard<std::mutex> lock(m_cacheLock);
        auto it = m_cache.find(cacheKey);
        if (it != m_cache.end()) {
            auto pos = std::find(m_lruKeys.begin(), m_lruKeys.end(), cacheKey);
            if (pos != m_lruKeys.end()) {
                m_lruKeys.erase(pos);
            }
            m_lruKeys.push_back(cacheKey);
            return it->second;
        }
    }

    // 2. ZIP 엔트리 메모리 압축 해제
    int len = WideCharToMultiByte(CP_UTF8, 0, zipPath.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (len <= 0) return nullptr;
    std::string utf8Path(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, zipPath.c_str(), -1, &utf8Path[0], len, nullptr, nullptr);

    mz_zip_archive zip = { 0 };
    if (!mz_zip_reader_init_file(&zip, utf8Path.c_str(), 0)) {
        return nullptr;
    }

    size_t extractedSize = 0;
    void* pBuf = mz_zip_reader_extract_to_heap(&zip, (mz_uint)entryIndex, &extractedSize, 0);
    mz_zip_reader_end(&zip);

    if (!pBuf || extractedSize == 0) {
        return nullptr;
    }

    // 3. 메모리 버퍼 디코딩 (메인 스레드 팩토리 사용)
    std::wstring displayPath = zipPath + L"|" + innerName;
    auto img = DecodeMemoryInternal(pBuf, extractedSize, displayPath, m_pWICFactory);
    mz_free(pBuf);

    if (img) {
        if (img->fileSize == 0 && uncompSize > 0) {
            img->fileSize = uncompSize;
        }
        std::lock_guard<std::mutex> lock(m_cacheLock);
        if (m_lruKeys.size() >= MAX_CACHE_COUNT) {
            std::wstring oldest = m_lruKeys.front();
            m_lruKeys.erase(m_lruKeys.begin());
            m_cache.erase(oldest);
        }
        m_cache[cacheKey] = img;
        m_lruKeys.push_back(cacheKey);
    }

    return img;
}

std::shared_ptr<LoadedImage> ImageEngine::DecodeMemory(const void* pData, size_t size, const std::wstring& displayPath) {
    return DecodeMemoryInternal(pData, size, displayPath, m_pWICFactory);
}

void ImageEngine::RequestPrefetch(const std::vector<std::wstring>& paths) {
    if (paths.empty()) return;
    std::vector<FileItem> items;
    items.reserve(paths.size());
    for (const auto& p : paths) {
        FileItem item;
        item.isFromArchive = false;
        item.filePath = p;
        items.push_back(item);
    }
    RequestPrefetchItems(items);
}

void ImageEngine::RequestPrefetchItems(const std::vector<FileItem>& items) {
    if (items.empty()) return;
    {
        std::lock_guard<std::mutex> lock(m_queueLock);
        m_prefetchItemQueue = items;
        m_cancelCurrentPrefetch = true; // 이전 큐 진행 중단 신호
    }
    if (m_hQueueEvent) {
        SetEvent(m_hQueueEvent);
    }
}

void ImageEngine::PrefetchWorkerLoop() {
    // 1. 워커 스레드 전용 COM MTA 초기화
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    // 2. 워커 스레드 전용 독립 WIC Factory 생성 (메인 STA 스레드와 COM 경계 완전 격리)
    IWICImagingFactory* pWorkerFactory = nullptr;
    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&pWorkerFactory)
    );

    while (!m_stopThread) {
        WaitForSingleObject(m_hQueueEvent, 200);
        if (m_stopThread) break;

        std::vector<FileItem> localQueue;
        {
            std::lock_guard<std::mutex> lock(m_queueLock);
            localQueue = m_prefetchItemQueue;
            m_prefetchItemQueue.clear();
            m_cancelCurrentPrefetch = false;
        }

        if (localQueue.empty() || !pWorkerFactory) continue;

        for (const auto& item : localQueue) {
            if (m_stopThread || m_cancelCurrentPrefetch) break;

            std::wstring cacheKey = item.isFromArchive ?
                (item.filePath + L"#" + std::to_wstring(item.archiveEntryIndex)) : item.filePath;

            // 이미 캐시에 있는지 확인
            {
                std::lock_guard<std::mutex> lock(m_cacheLock);
                if (m_cache.find(cacheKey) != m_cache.end()) {
                    continue;
                }
            }

            std::shared_ptr<LoadedImage> img = nullptr;
            if (item.isFromArchive) {
                // ZIP 디코딩
                int len = WideCharToMultiByte(CP_UTF8, 0, item.filePath.c_str(), -1, nullptr, 0, nullptr, nullptr);
                if (len > 0) {
                    std::string utf8Path(len, '\0');
                    WideCharToMultiByte(CP_UTF8, 0, item.filePath.c_str(), -1, &utf8Path[0], len, nullptr, nullptr);
                    mz_zip_archive zip = { 0 };
                    if (mz_zip_reader_init_file(&zip, utf8Path.c_str(), 0)) {
                        size_t extractedSize = 0;
                        void* pBuf = mz_zip_reader_extract_to_heap(&zip, (mz_uint)item.archiveEntryIndex, &extractedSize, 0);
                        mz_zip_reader_end(&zip);
                        if (pBuf && extractedSize > 0) {
                            std::wstring displayPath = item.filePath + L"|" + item.displayName;
                            img = DecodeMemoryInternal(pBuf, extractedSize, displayPath, pWorkerFactory);
                            mz_free(pBuf);
                        }
                    }
                }
            } else {
                img = DecodeFileInternal(item.filePath, pWorkerFactory);
            }

            if (img && !m_stopThread && !m_cancelCurrentPrefetch) {
                std::lock_guard<std::mutex> lock(m_cacheLock);
                if (m_cache.find(cacheKey) == m_cache.end()) {
                    if (m_lruKeys.size() >= MAX_CACHE_COUNT) {
                        std::wstring oldest = m_lruKeys.front();
                        m_lruKeys.erase(m_lruKeys.begin());
                        m_cache.erase(oldest);
                    }
                    m_cache[cacheKey] = img;
                    m_lruKeys.push_back(cacheKey);
                }
            }
        }
    }

    if (pWorkerFactory) {
        pWorkerFactory->Release();
        pWorkerFactory = nullptr;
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
    if (!pFactory || !pSource) return nullptr;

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
            case 6: // 90 CW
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

std::shared_ptr<LoadedImage> ImageEngine::DecodeDecoderInternal(IWICBitmapDecoder* pDecoder, const std::wstring& displayPath, ULONGLONG fileSize, IWICImagingFactory* pFactory) {
    if (!pDecoder || !pFactory) return nullptr;

    UINT frameCount = 0;
    pDecoder->GetFrameCount(&frameCount);
    if (frameCount == 0) {
        return nullptr;
    }

    auto loaded = std::make_shared<LoadedImage>();
    loaded->filePath = displayPath;
    loaded->fileSize = fileSize;

    // 파일 확장자 구하기
    LPCWSTR ext = PathFindExtensionW(displayPath.c_str());
    if (ext) {
        loaded->fileType = ext;
        std::transform(loaded->fileType.begin(), loaded->fileType.end(), loaded->fileType.begin(), ::towupper);
    }

    bool isIco = (loaded->fileType == L".ICO" || loaded->fileType == L".CUR");
    bool isGif = false;
    GUID containerFormat = {};
    if (SUCCEEDED(pDecoder->GetContainerFormat(&containerFormat))) {
        if (IsEqualGUID(containerFormat, GUID_ContainerFormatGif)) {
            isGif = true;
        }
    }
    if (!isGif && (loaded->fileType == L".GIF")) {
        isGif = true;
    }

    // GIF 전용 표준 캔버스 합성 엔진 (Canvas Composition & Disposal Method 완벽 처리)
    if (isGif) {
        UINT canvasW = 0, canvasH = 0;
        IWICMetadataQueryReader* pDecQuery = nullptr;
        if (SUCCEEDED(pDecoder->GetMetadataQueryReader(&pDecQuery)) && pDecQuery) {
            PROPVARIANT pvW, pvH;
            PropVariantInit(&pvW);
            PropVariantInit(&pvH);
            if (SUCCEEDED(pDecQuery->GetMetadataByName(L"/logscrdesc/Width", &pvW)) && pvW.vt == VT_UI2) {
                canvasW = pvW.uiVal;
            }
            if (SUCCEEDED(pDecQuery->GetMetadataByName(L"/logscrdesc/Height", &pvH)) && pvH.vt == VT_UI2) {
                canvasH = pvH.uiVal;
            }
            PropVariantClear(&pvW);
            PropVariantClear(&pvH);
            pDecQuery->Release();
        }

        if (canvasW == 0 || canvasH == 0) {
            IWICBitmapFrameDecode* pF0 = nullptr;
            if (SUCCEEDED(pDecoder->GetFrame(0, &pF0)) && pF0) {
                pF0->GetSize(&canvasW, &canvasH);
                pF0->Release();
            }
        }
        if (canvasW == 0 || canvasH == 0) return nullptr;

        loaded->totalWidth = canvasW;
        loaded->totalHeight = canvasH;
        loaded->isAnimated = (frameCount > 1);
        loaded->isIconMultiFrame = false;

        // 고화질/대용량 GIF 메모리 예산 (최대 512MB RAM 안전 한도)
        size_t bytesPerFrame = (size_t)canvasW * canvasH * 4;
        size_t maxFramesBudget = 300;
        if (bytesPerFrame > 0) {
            maxFramesBudget = (512ULL * 1024ULL * 1024ULL) / bytesPerFrame;
            if (maxFramesBudget < 20) maxFramesBudget = 20;
            if (maxFramesBudget > 500) maxFramesBudget = 500;
        }
        UINT maxFramesToLoad = std::min(frameCount, (UINT)maxFramesBudget);

        std::vector<uint32_t> canvas(canvasW * canvasH, 0x00000000);
        std::vector<uint32_t> prevCanvas;
        UINT prevDisposal = 0;
        UINT prevLeft = 0, prevTop = 0, prevW = 0, prevH = 0;

        HDC hdcScreen = GetDC(nullptr);

        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = (LONG)canvasW;
        bmi.bmiHeader.biHeight = -(LONG)canvasH; // top-down
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        for (UINT i = 0; i < maxFramesToLoad; ++i) {
            IWICBitmapFrameDecode* pFrame = nullptr;
            HRESULT hr = pDecoder->GetFrame(i, &pFrame);
            if (FAILED(hr) || !pFrame) continue;

            UINT rawW = 0, rawH = 0;
            pFrame->GetSize(&rawW, &rawH);
            if (rawW == 0 || rawH == 0) {
                pFrame->Release();
                continue;
            }

            UINT frameLeft = 0, frameTop = 0;
            UINT delayMs = 100;
            UINT disposal = 0;

            IWICMetadataQueryReader* pFrameQuery = nullptr;
            if (SUCCEEDED(pFrame->GetMetadataQueryReader(&pFrameQuery)) && pFrameQuery) {
                PROPVARIANT pv;
                PropVariantInit(&pv);
                if (SUCCEEDED(pFrameQuery->GetMetadataByName(L"/imgdesc/Left", &pv)) && pv.vt == VT_UI2) {
                    frameLeft = pv.uiVal;
                    PropVariantClear(&pv);
                }
                if (SUCCEEDED(pFrameQuery->GetMetadataByName(L"/imgdesc/Top", &pv)) && pv.vt == VT_UI2) {
                    frameTop = pv.uiVal;
                    PropVariantClear(&pv);
                }
                if (SUCCEEDED(pFrameQuery->GetMetadataByName(L"/grctlext/Delay", &pv)) && pv.vt == VT_UI2) {
                    if (pv.uiVal > 0) delayMs = pv.uiVal * 10;
                    PropVariantClear(&pv);
                }
                if (SUCCEEDED(pFrameQuery->GetMetadataByName(L"/grctlext/Disposal", &pv)) && pv.vt == VT_UI1) {
                    disposal = pv.bVal;
                    PropVariantClear(&pv);
                }
                pFrameQuery->Release();
            }

            if (delayMs < 20) delayMs = 100;

            // 1) 이전 프레임의 Disposal 처리
            if (i > 0) {
                if (prevDisposal == 3 && !prevCanvas.empty()) {
                    canvas = prevCanvas;
                } else if (prevDisposal == 2) {
                    for (UINT y = 0; y < prevH; ++y) {
                        UINT dy = prevTop + y;
                        if (dy >= canvasH) break;
                        for (UINT x = 0; x < prevW; ++x) {
                            UINT dx = prevLeft + x;
                            if (dx >= canvasW) break;
                            canvas[dy * canvasW + dx] = 0x00000000;
                        }
                    }
                }
            }

            // 2) 현재 프레임이 Disposal == 3인 경우 합성 전 캔버스 백업
            if (disposal == 3) {
                prevCanvas = canvas;
            }

            // 3) 이번 프레임의 픽셀을 32bpp BGRA로 변환
            IWICFormatConverter* pConv = nullptr;
            hr = pFactory->CreateFormatConverter(&pConv);
            if (SUCCEEDED(hr) && pConv) {
                hr = pConv->Initialize(pFrame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0f, WICBitmapPaletteTypeCustom);
                if (SUCCEEDED(hr)) {
                    std::vector<uint32_t> framePixels(rawW * rawH);
                    hr = pConv->CopyPixels(nullptr, rawW * 4, rawW * rawH * 4, (BYTE*)framePixels.data());
                    if (SUCCEEDED(hr)) {
                        // 4) 캔버스에 프레임 합성: WIC 변환 결과 a > 0인 불투명 픽셀만 덮어씀 (a == 0인 투명 픽셀은 이전 캔버스 배경 100% 보존)
                        for (UINT y = 0; y < rawH; ++y) {
                            UINT dy = frameTop + y;
                            if (dy >= canvasH) break;
                            for (UINT x = 0; x < rawW; ++x) {
                                UINT dx = frameLeft + x;
                                if (dx >= canvasW) break;

                                uint32_t px = framePixels[y * rawW + x];
                                uint8_t a = (uint8_t)(px >> 24);

                                if (a > 0) {
                                    canvas[dy * canvasW + dx] = px | 0xFF000000;
                                }
                            }
                        }
                    }
                }
                pConv->Release();
            }

            pFrame->Release();

            // 5) 합성된 캔버스를 32bpp DIBSection HBITMAP으로 생성
            void* pDstBits = nullptr;
            HBITMAP hBmp = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, &pDstBits, nullptr, 0);
            if (hBmp && pDstBits) {
                memcpy(pDstBits, canvas.data(), canvasW * canvasH * 4);

                ImageFrame f;
                f.hBitmap = hBmp;
                f.width = canvasW;
                f.height = canvasH;
                f.delayMs = delayMs;
                CheckAlpha(hBmp, canvasW, canvasH, f.hasAlpha);
                loaded->frames.push_back(f);
            } else {
                break;
            }

            prevDisposal = disposal;
            prevLeft = frameLeft;
            prevTop = frameTop;
            prevW = rawW;
            prevH = rawH;
        }

        ReleaseDC(nullptr, hdcScreen);

        if (loaded->frames.empty()) {
            return nullptr;
        }
        return loaded;
    }

    UINT maxFramesToLoad = (frameCount > 1) ? std::min(frameCount, 300u) : 1u;
    loaded->isAnimated = (frameCount > 1) && !isIco;
    loaded->isIconMultiFrame = isIco && (frameCount > 1);

    for (UINT i = 0; i < maxFramesToLoad; ++i) {
        IWICBitmapFrameDecode* pFrame = nullptr;
        HRESULT hr = pDecoder->GetFrame(i, &pFrame);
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

        bool frameHasAlpha = false;
        HBITMAP hBmp = CreateHBITMAPFromWIC(pFactory, pFrame, w, h, frameHasAlpha);

        // EXIF 자동 회전 적용
        if (m_autoRotate && hBmp && i == 0 && loaded->orientation > 1) {
            hBmp = ApplyOrientationDirect(hBmp, w, h, loaded->orientation, w, h);
            loaded->totalWidth = w;
            loaded->totalHeight = h;
        }

        if (hBmp) {
            ImageFrame f;
            f.hBitmap = hBmp;
            f.width = w;
            f.height = h;
            f.hasAlpha = frameHasAlpha;

            // 프레임 딜레이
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

    if (loaded->frames.empty()) {
        return nullptr;
    }

    return loaded;
}

static std::shared_ptr<LoadedImage> BuildLoadedFromSingleBitmap(const std::wstring& path, HBITMAP hBmp, UINT w, UINT h, int orientation, bool autoRotate) {
    if (!hBmp || w == 0 || h == 0) return nullptr;

    if (autoRotate && orientation > 1) {
        hBmp = ApplyOrientationDirect(hBmp, w, h, orientation, w, h);
    }

    auto loaded = std::make_shared<LoadedImage>();
    loaded->filePath = path;
    loaded->totalWidth = w;
    loaded->totalHeight = h;
    loaded->orientation = orientation;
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
    f.hBitmap = hBmp;
    f.width = w;
    f.height = h;
    f.delayMs = 100;
    CheckAlpha(hBmp, w, h, f.hasAlpha);
    loaded->frames.push_back(f);
    return loaded;
}

std::shared_ptr<LoadedImage> ImageEngine::DecodeFileInternal(const std::wstring& path, IWICImagingFactory* pFactory) {
    if (path.empty() || !pFactory) return nullptr;

    if (FileList::IsMediaOrVideoExtension(path)) {
        return nullptr;
    }

    // 1. 자체 C++ 커스텀 디코더 우선 처리 (TGA, PSD, HDR, DDS, PCX, Netpbm)
    if (CustomImageDecoders::IsCustomFormat(path)) {
        UINT custW = 0, custH = 0;
        HBITMAP hCustBmp = CustomImageDecoders::Decode(path, custW, custH);
        if (hCustBmp) {
            return BuildLoadedFromSingleBitmap(path, hCustBmp, custW, custH, 1, m_autoRotate);
        }
    }

    // 2. Windows WIC 디코더 시도
    IWICBitmapDecoder* pDecoder = nullptr;
    HRESULT hr = pFactory->CreateDecoderFromFilename(
        path.c_str(),
        nullptr,
        GENERIC_READ,
        WICDecodeMetadataCacheOnDemand,
        &pDecoder
    );

    if (SUCCEEDED(hr) && pDecoder) {
        ULONGLONG fileSize = 0;
        WIN32_FILE_ATTRIBUTE_DATA fad;
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
            LARGE_INTEGER li;
            li.LowPart = fad.nFileSizeLow;
            li.HighPart = fad.nFileSizeHigh;
            fileSize = li.QuadPart;
        }

        auto loaded = DecodeDecoderInternal(pDecoder, path, fileSize, pFactory);
        pDecoder->Release();
        if (loaded) return loaded;
    }

    // 3. 차세대 포맷(.webp, .heic, .heif, .avif, .jxl) 내장 정적 디코더 Fallback (MS Store 코덱 비의존)
    if (ExtraCodecDecoders::CanHandleExtension(path)) {
        auto loaded = ExtraCodecDecoders::DecodeFile(path, m_autoRotate);
        if (loaded) return loaded;
    }

    // 4. 카메라 RAW(.arw, .cr2, .cr3, .nef 등) 내장 고해상도 JPEG 프리뷰 Fallback 및 기타 커스텀 Fallback
    if (CustomImageDecoders::IsRawFormat(path)) {
        UINT custW = 0, custH = 0;
        int rawOrient = 1;
        HBITMAP hRawBmp = CustomImageDecoders::DecodeRawPreview(path, custW, custH, &rawOrient);
        if (hRawBmp) {
            return BuildLoadedFromSingleBitmap(path, hRawBmp, custW, custH, rawOrient, m_autoRotate);
        }
    } else {
        UINT custW = 0, custH = 0;
        HBITMAP hCustBmp = CustomImageDecoders::Decode(path, custW, custH);
        if (hCustBmp) {
            return BuildLoadedFromSingleBitmap(path, hCustBmp, custW, custH, 1, m_autoRotate);
        }
    }

    return nullptr;
}

std::shared_ptr<LoadedImage> ImageEngine::DecodeMemoryInternal(const void* pData, size_t size, const std::wstring& displayPath, IWICImagingFactory* pFactory) {
    if (!pData || size == 0 || !pFactory) return nullptr;

    IWICStream* pStream = nullptr;
    HRESULT hr = pFactory->CreateStream(&pStream);
    if (SUCCEEDED(hr) && pStream) {
        hr = pStream->InitializeFromMemory((BYTE*)pData, (DWORD)size);
        if (SUCCEEDED(hr)) {
            IWICBitmapDecoder* pDecoder = nullptr;
            hr = pFactory->CreateDecoderFromStream(
                pStream,
                nullptr,
                WICDecodeMetadataCacheOnDemand,
                &pDecoder
            );

            if (SUCCEEDED(hr) && pDecoder) {
                auto loaded = DecodeDecoderInternal(pDecoder, displayPath, (ULONGLONG)size, pFactory);
                pDecoder->Release();
                if (loaded) {
                    pStream->Release();
                    return loaded;
                }
            }
        }
        pStream->Release();
    }

    if (ExtraCodecDecoders::CanHandleExtension(displayPath)) {
        return ExtraCodecDecoders::DecodeMemory((const uint8_t*)pData, size, displayPath, m_autoRotate);
    }

    return nullptr;
}
