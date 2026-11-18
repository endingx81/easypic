#pragma once

#include "Common.h"

struct ImageFrame {
    HBITMAP hBitmap = nullptr;
    UINT width = 0;
    UINT height = 0;
    UINT delayMs = 100; // GIF animation delay
    bool hasAlpha = false;
};

struct LoadedImage {
    std::wstring filePath;
    std::vector<ImageFrame> frames;
    UINT totalWidth = 0;
    UINT totalHeight = 0;
    int currentFrame = 0;
    bool isAnimated = false;
    bool isIconMultiFrame = false;
    int orientation = 1; // EXIF Orientation 1~8
    ULONGLONG fileSize = 0;
    std::wstring fileType;

    ~LoadedImage() {
        for (auto& f : frames) {
            if (f.hBitmap) {
                DeleteObject(f.hBitmap);
                f.hBitmap = nullptr;
            }
        }
        frames.clear();
    }
};

class ImageEngine {
public:
    static ImageEngine& Instance();

    bool Initialize();
    void Shutdown();

    // 동기식 디코딩 (캐시 우선 확인)
    std::shared_ptr<LoadedImage> LoadImageFile(const std::wstring& path);

    // 비동기 앞뒤 프리페칭 요청
    void RequestPrefetch(const std::vector<std::wstring>& paths);

    // 캐시 정리
    void ClearCache();

    // 촬영 방향(EXIF Orientation) 자동 회전 제어
    void SetAutoRotate(bool enable) {
        if (m_autoRotate != enable) {
            m_autoRotate = enable;
            ClearCache();
        }
    }
    bool GetAutoRotate() const { return m_autoRotate; }

    IWICImagingFactory* GetWICFactory() const { return m_pWICFactory; }

private:
    ImageEngine();
    ~ImageEngine();

    // WIC를 통한 실제 디코딩
    std::shared_ptr<LoadedImage> DecodeFileInternal(const std::wstring& path);

    // 백그라운드 프리페치 스레드 루프
    void PrefetchWorkerLoop();

    std::atomic<bool> m_autoRotate{true};

    IWICImagingFactory* m_pWICFactory = nullptr;

    // WIC 디코딩 스레드 동기화 락
    std::mutex m_decodeLock;

    // LRU 캐시
    std::mutex m_cacheLock;
    std::unordered_map<std::wstring, std::shared_ptr<LoadedImage>> m_cache;
    std::vector<std::wstring> m_lruKeys;
    const size_t MAX_CACHE_COUNT = 8;

    // 프리페치 큐 & 스레드
    std::mutex m_queueLock;
    std::vector<std::wstring> m_prefetchQueue;
    std::thread m_prefetchThread;
    std::atomic<bool> m_stopThread{false};
    HANDLE m_hQueueEvent = nullptr;
};

