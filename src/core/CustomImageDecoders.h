#pragma once

#include "Common.h"

class CustomImageDecoders {
public:
    // 커스텀 디코더가 우선 처리하는 확장자인지 확인 (TGA, PSD, HDR, DDS, PCX, Netpbm)
    static bool IsCustomFormat(const std::wstring& path);

    // 카메라 RAW 확장자인지 확인 (WIC 실패 시 내장 JPEG 프리뷰 Fallback)
    static bool IsRawFormat(const std::wstring& path);

    // 커스텀 디코딩 또는 RAW 내장 프리뷰 추출 (성공 시 32bpp HBITMAP 및 가로/세로 반환)
    static HBITMAP Decode(const std::wstring& path, UINT& outWidth, UINT& outHeight);
    static HBITMAP DecodeRawPreview(const std::wstring& path, UINT& outWidth, UINT& outHeight, int* outOrientation = nullptr);

private:
    static HBITMAP DecodeTGA(const std::wstring& path, UINT& outW, UINT& outH);
    static HBITMAP DecodePSD(const std::wstring& path, UINT& outW, UINT& outH);
    static HBITMAP DecodeHDR(const std::wstring& path, UINT& outW, UINT& outH);
    static HBITMAP DecodeDDS(const std::wstring& path, UINT& outW, UINT& outH);
    static HBITMAP DecodePCX(const std::wstring& path, UINT& outW, UINT& outH);
    static HBITMAP DecodePNM(const std::wstring& path, UINT& outW, UINT& outH);
};
