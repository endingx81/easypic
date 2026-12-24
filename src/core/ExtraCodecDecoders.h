#pragma once

#include "Common.h"
#include "ImageEngine.h"

class ExtraCodecDecoders {
public:
    // 내장 정적 디코더(.webp, .heic, .heif, .avif, .jxl) 대상 확장자인지 확인
    static bool CanHandleExtension(const std::wstring& path);

    // 파일 경로로부터 디코딩 (MS Store WIC 코덱 없는 환경 Fallback)
    static std::shared_ptr<LoadedImage> DecodeFile(const std::wstring& path, bool autoRotate = true);

    // 메모리 버퍼로부터 디코딩 (ZIP/CBZ 내부 이미지 및 파일 공통 사용)
    static std::shared_ptr<LoadedImage> DecodeMemory(const uint8_t* pData, size_t size, const std::wstring& displayPath, bool autoRotate = true);
};
