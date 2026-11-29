#pragma once

#include "Common.h"
#include "FileList.h"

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

    // 동기식 디코딩 (일반 파일)
    std::shared_ptr<LoadedImage> LoadImageFile(const std::wstring& path);

    // 동기식 디코딩 (FileItem 추상화: 디스크 파일 또는 ZIP 내부 이미지)
    std::shared_ptr<LoadedImage> LoadItem(const FileItem& item);

    // ZIP 내부 엔트리 디코딩
    std::shared_ptr<LoadedImage> LoadFromZip(const std::wstring& zipPath, int entryIndex, const std::wstring& innerName, ULONGLONG uncompSize = 0);

    // 메모리 버퍼로부터 WIC 디코딩
    std::shared_ptr<LoadedImage> DecodeMemory(const void* pData, size_t size, const std::wstring& displayPath);

    // 비동기 앞뒤 프리페칭 요청 (일반 파일 경로)
    void RequestPrefetch(const std::vector<std::wstring>& paths);

    // 비동기 앞뒤 프리페칭 요청 (FileItem 목록)
    void RequestPrefetchItems(const std::vector<FileItem>& items);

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

    // WIC를 통한 파일 디코딩 (스레드별 독립 WIC Factory 전달)
    std::shared_ptr<LoadedImage> DecodeFileInternal(const std::wstring& path, IWICImagingFactory* pFactory);

    // WIC를 통한 메모리 디코딩 (스레드별 독립 WIC Factory 전달)
    std::shared_ptr<LoadedImage> DecodeMemoryInternal(const void* pData, size_t size, const std::wstring& displayPath, IWICImagingFactory* pFactory);

    // IWICBitmapDecoder 공통 프레임 디코더
    std::shared_ptr<LoadedImage> DecodeDecoderInternal(IWICBitmapDecoder* pDecoder, const std::wstring& displayPath, ULONGLONG fileSize, IWICImagingFactory* pFactory);

    // 백그라운드 프리페치 스레드 루프
    void PrefetchWorkerLoop();

    std::atomic<bool> m_autoRotate{true};

    // 메인 UI 스레드(STA) 전용 WIC Factory
    IWICImagingFactory* m_pWICFactory = nullptr;

    // LRU 캐시
    std::mutex m_cacheLock;
    std::unordered_map<std::wstring, std::shared_ptr<LoadedImage>> m_cache;
    std::vector<std::wstring> m_lruKeys;
    const size_t MAX_CACHE_COUNT = 16;

    // 프리페치 큐 & 스레드
    std::mutex m_queueLock;
    std::vector<FileItem> m_prefetchItemQueue;
    std::thread m_prefetchThread;
    std::atomic<bool> m_stopThread{false};
    std::atomic<bool> m_cancelCurrentPrefetch{false};
    HANDLE m_hQueueEvent = nullptr;
};
