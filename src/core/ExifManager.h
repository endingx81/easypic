#pragma once

#include "Common.h"

struct ExifItem {
    std::wstring category; // 예: "기본 정보", "카메라", "촬영 설정", "위치(GPS)"
    std::wstring name;     // 예: "촬영 일시", "카메라 모델", "조리개(F-Number)"
    std::wstring value;    // 예: "2024-05-12 14:32:01", "Canon EOS R5", "f/2.8"
};

struct ExifData {
    std::wstring filePath;
    std::wstring dateTimeOriginal; // 36867
    std::wstring cameraMake;       // 271
    std::wstring cameraModel;      // 272
    std::wstring lensModel;        // 42036
    std::wstring exposureTime;     // 33434
    std::wstring fNumber;          // 33437
    std::wstring isoSpeed;         // 34855
    std::wstring focalLength;      // 37386
    std::wstring imageDescription; // 270
    std::wstring artist;           // 315
    std::wstring copyright;        // 33432
    std::wstring userComment;      // 37510
    std::wstring software;         // 305
    std::wstring orientationStr;   // 274
    std::wstring gpsLatLong;

    std::vector<ExifItem> allItems;
    bool hasExif = false;
};

class ExifManager {
public:
    static ExifManager& Instance();

    // 파일에서 EXIF 메타데이터 파싱
    bool LoadExif(const std::wstring& filePath, ExifData& outData);

    // EXIF 메타데이터 안전 수정 및 저장 (트랜잭션 저장)
    bool SaveExif(const std::wstring& filePath, const ExifData& inData, std::wstring& errorMsg);

private:
    ExifManager();
    ~ExifManager();
};

