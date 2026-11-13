#pragma once

#include "Common.h"

class CustomImageDecoders {
public:
    // 커스텀 디코더가 지원하는 확장자인지 확인
    static bool IsCustomFormat(const std::wstring& path);

    // 커스텀 디코딩 수행 (성공 시 32bpp HBITMAP 및 가로/세로 반환)
    static HBITMAP Decode(const std::wstring& path, UINT& outWidth, UINT& outHeight);

private:
    static HBITMAP DecodeTGA(const std::wstring& path, UINT& outW, UINT& outH);
    static HBITMAP DecodePSD(const std::wstring& path, UINT& outW, UINT& outH);
    static HBITMAP DecodeHDR(const std::wstring& path, UINT& outW, UINT& outH);
    static HBITMAP DecodeDDS(const std::wstring& path, UINT& outW, UINT& outH);
    static HBITMAP DecodePCX(const std::wstring& path, UINT& outW, UINT& outH);
    static HBITMAP DecodePNM(const std::wstring& path, UINT& outW, UINT& outH);
};

