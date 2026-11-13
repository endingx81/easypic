#include "ExifManager.h"
#include "ImageEngine.h"

ExifManager& ExifManager::Instance() {
    static ExifManager instance;
    return instance;
}

ExifManager::ExifManager() {
}

ExifManager::~ExifManager() {
}

static std::wstring PropVariantToWString(const PROPVARIANT& pv) {
    if (pv.vt == VT_EMPTY || pv.vt == VT_NULL) return L"";

    if (pv.vt == VT_LPWSTR && pv.pwszVal) {
        return pv.pwszVal;
    }
    if (pv.vt == VT_LPSTR && pv.pszVal) {
        int len = MultiByteToWideChar(CP_ACP, 0, pv.pszVal, -1, nullptr, 0);
        if (len > 0) {
            std::wstring s(len - 1, L'\0');
            MultiByteToWideChar(CP_ACP, 0, pv.pszVal, -1, &s[0], len);
            return s;
        }
    }
    if (pv.vt == VT_UI2) {
        return std::to_wstring(pv.uiVal);
    }
    if (pv.vt == VT_UI4) {
        return std::to_wstring(pv.ulVal);
    }
    if (pv.vt == VT_I4) {
        return std::to_wstring(pv.lVal);
    }
    if (pv.vt == VT_R8) {
        wchar_t buf[64];
        swprintf_s(buf, L"%.2f", pv.dblVal);
        return buf;
    }
    if (pv.vt == (VT_VECTOR | VT_UI1) && pv.caub.pElems) {
        // XPKeywords or XPTitle (UCS-2 LE)
        return std::wstring((wchar_t*)pv.caub.pElems, pv.caub.cElems / 2);
    }
    return L"";
}

static std::wstring FormatExifDateForDisplay(const std::wstring& raw) {
    if (raw.length() >= 10 && raw[4] == L':' && raw[7] == L':') {
        std::wstring res = raw;
        res[4] = L'-';
        res[7] = L'-';
        return res;
    }
    return raw;
}

static std::wstring FormatExifDateForSave(const std::wstring& disp) {
    if (disp.length() >= 10 && (disp[4] == L'-' || disp[4] == L'/' || disp[4] == L'.') &&
                               (disp[7] == L'-' || disp[7] == L'/' || disp[7] == L'.')) {
        std::wstring res = disp;
        res[4] = L':';
        res[7] = L':';
        return res;
    }
    return disp;
}

static bool QueryExifString(IWICMetadataQueryReader* pReader, LPCWSTR query, std::wstring& outStr) {
    if (!pReader) return false;
    PROPVARIANT pv;
    PropVariantInit(&pv);
    HRESULT hr = pReader->GetMetadataByName(query, &pv);
    if (SUCCEEDED(hr)) {
        outStr = PropVariantToWString(pv);
        PropVariantClear(&pv);
        return !outStr.empty();
    }
    return false;
}

bool ExifManager::LoadExif(const std::wstring& filePath, ExifData& outData) {
    outData = ExifData();
    outData.filePath = filePath;

    IWICImagingFactory* pFactory = ImageEngine::Instance().GetWICFactory();
    if (!pFactory) return false;

    IWICBitmapDecoder* pDecoder = nullptr;
    HRESULT hr = pFactory->CreateDecoderFromFilename(
        filePath.c_str(),
        nullptr,
        GENERIC_READ,
        WICDecodeMetadataCacheOnDemand,
        &pDecoder
    );
    if (FAILED(hr) || !pDecoder) {
        return false;
    }

    IWICBitmapFrameDecode* pFrame = nullptr;
    hr = pDecoder->GetFrame(0, &pFrame);
    if (FAILED(hr) || !pFrame) {
        pDecoder->Release();
        return false;
    }

    IWICMetadataQueryReader* pReader = nullptr;
    hr = pFrame->GetMetadataQueryReader(&pReader);
    if (SUCCEEDED(hr) && pReader) {
        outData.hasExif = true;

        // 1. 촬영 일시
        if (!QueryExifString(pReader, L"/app1/ifd/exif/{ushort=36867}", outData.dateTimeOriginal)) {
            if (!QueryExifString(pReader, L"/ifd/exif/{ushort=36867}", outData.dateTimeOriginal)) {
                if (!QueryExifString(pReader, L"/app1/ifd/{ushort=306}", outData.dateTimeOriginal)) {
                    QueryExifString(pReader, L"/ifd/{ushort=306}", outData.dateTimeOriginal);
                }
            }
        }
        outData.dateTimeOriginal = FormatExifDateForDisplay(outData.dateTimeOriginal);

        // 2. 카메라 정보
        if (!QueryExifString(pReader, L"/app1/ifd/{ushort=271}", outData.cameraMake)) {
            QueryExifString(pReader, L"/ifd/{ushort=271}", outData.cameraMake);
        }
        if (!QueryExifString(pReader, L"/app1/ifd/{ushort=272}", outData.cameraModel)) {
            QueryExifString(pReader, L"/ifd/{ushort=272}", outData.cameraModel);
        }
        if (!QueryExifString(pReader, L"/app1/ifd/exif/{ushort=42036}", outData.lensModel)) {
            QueryExifString(pReader, L"/ifd/exif/{ushort=42036}", outData.lensModel);
        }

        // 3. 노출 및 렌즈 설정
        if (!QueryExifString(pReader, L"/app1/ifd/exif/{ushort=33434}", outData.exposureTime)) {
            QueryExifString(pReader, L"/ifd/exif/{ushort=33434}", outData.exposureTime);
        }
        if (!QueryExifString(pReader, L"/app1/ifd/exif/{ushort=33437}", outData.fNumber)) {
            QueryExifString(pReader, L"/ifd/exif/{ushort=33437}", outData.fNumber);
        }
        if (!QueryExifString(pReader, L"/app1/ifd/exif/{ushort=34855}", outData.isoSpeed)) {
            QueryExifString(pReader, L"/ifd/exif/{ushort=34855}", outData.isoSpeed);
        }
        if (!QueryExifString(pReader, L"/app1/ifd/exif/{ushort=37386}", outData.focalLength)) {
            QueryExifString(pReader, L"/ifd/exif/{ushort=37386}", outData.focalLength);
        }

        // 4. 설명, 저작권, 소프트웨어
        if (!QueryExifString(pReader, L"/app1/ifd/{ushort=270}", outData.imageDescription)) {
            if (!QueryExifString(pReader, L"/app1/ifd/{ushort=40091}", outData.imageDescription)) {
                QueryExifString(pReader, L"/ifd/{ushort=270}", outData.imageDescription);
            }
        }
        if (!QueryExifString(pReader, L"/app1/ifd/{ushort=315}", outData.artist)) {
            QueryExifString(pReader, L"/ifd/{ushort=315}", outData.artist);
        }
        if (!QueryExifString(pReader, L"/app1/ifd/{ushort=33432}", outData.copyright)) {
            QueryExifString(pReader, L"/ifd/{ushort=33432}", outData.copyright);
        }
        if (!QueryExifString(pReader, L"/app1/ifd/{ushort=305}", outData.software)) {
            QueryExifString(pReader, L"/ifd/{ushort=305}", outData.software);
        }

        // 5. 방향(Orientation)
        std::wstring oriVal;
        if (!QueryExifString(pReader, L"/app1/ifd/{ushort=274}", oriVal)) {
            QueryExifString(pReader, L"/ifd/{ushort=274}", oriVal);
        }
        if (!oriVal.empty()) {
            if (oriVal == L"1") outData.orientationStr = L"표준 (0°)";
            else if (oriVal == L"3") outData.orientationStr = L"180° 회전";
            else if (oriVal == L"6") outData.orientationStr = L"90° 시계방향 회전";
            else if (oriVal == L"8") outData.orientationStr = L"270° 시계방향 회전";
            else outData.orientationStr = oriVal;
        }

        // 전체 아이템 리스트 생성
        if (!outData.dateTimeOriginal.empty())
            outData.allItems.push_back({ L"촬영 정보", L"촬영 일시", outData.dateTimeOriginal });
        if (!outData.cameraMake.empty())
            outData.allItems.push_back({ L"카메라", L"제조사", outData.cameraMake });
        if (!outData.cameraModel.empty())
            outData.allItems.push_back({ L"카메라", L"모델명", outData.cameraModel });
        if (!outData.lensModel.empty())
            outData.allItems.push_back({ L"카메라", L"렌즈 모델", outData.lensModel });
        if (!outData.exposureTime.empty())
            outData.allItems.push_back({ L"촬영 설정", L"노출 시간(초)", outData.exposureTime });
        if (!outData.fNumber.empty())
            outData.allItems.push_back({ L"촬영 설정", L"조리개(F값)", outData.fNumber });
        if (!outData.isoSpeed.empty())
            outData.allItems.push_back({ L"촬영 설정", L"ISO 감도", outData.isoSpeed });
        if (!outData.focalLength.empty())
            outData.allItems.push_back({ L"촬영 설정", L"초점 거리(mm)", outData.focalLength });
        if (!outData.imageDescription.empty())
            outData.allItems.push_back({ L"설명 / 제목", L"설명", outData.imageDescription });
        if (!outData.artist.empty())
            outData.allItems.push_back({ L"저작자", L"작가(Artist)", outData.artist });
        if (!outData.copyright.empty())
            outData.allItems.push_back({ L"저작자", L"저작권(Copyright)", outData.copyright });
        if (!outData.software.empty())
            outData.allItems.push_back({ L"기타", L"소프트웨어", outData.software });
        if (!outData.orientationStr.empty())
            outData.allItems.push_back({ L"기타", L"원본 방향", outData.orientationStr });

        pReader->Release();
    }

    pFrame->Release();
    pDecoder->Release();

    return outData.hasExif;
}

bool ExifManager::SaveExif(const std::wstring& filePath, const ExifData& inData, std::wstring& errorMsg) {
    IWICImagingFactory* pFactory = ImageEngine::Instance().GetWICFactory();
    if (!pFactory) {
        errorMsg = L"WIC 팩토리가 초기화되지 않았습니다.";
        return false;
    }

    // 원본 디코더 생성
    IWICBitmapDecoder* pDecoder = nullptr;
    HRESULT hr = pFactory->CreateDecoderFromFilename(
        filePath.c_str(),
        nullptr,
        GENERIC_READ,
        WICDecodeMetadataCacheOnDemand,
        &pDecoder
    );
    if (FAILED(hr) || !pDecoder) {
        errorMsg = L"원본 이미지 파일을 열 수 없습니다.";
        return false;
    }

    IWICBitmapFrameDecode* pFrameDecode = nullptr;
    hr = pDecoder->GetFrame(0, &pFrameDecode);
    if (FAILED(hr) || !pFrameDecode) {
        pDecoder->Release();
        errorMsg = L"이미지 프레임을 읽을 수 없습니다.";
        return false;
    }

    // 파일 확장자 확인 (주로 JPEG, TIFF 등 지원)
    GUID containerFormat;
    hr = pDecoder->GetContainerFormat(&containerFormat);
    if (FAILED(hr)) {
        pFrameDecode->Release();
        pDecoder->Release();
        errorMsg = L"컨테이너 형식을 감지할 수 없습니다.";
        return false;
    }

    // 임시 파일 경로
    std::wstring tempPath = filePath + L".tmp_exif";

    // 인코더 생성
    IWICBitmapEncoder* pEncoder = nullptr;
    hr = pFactory->CreateEncoder(containerFormat, nullptr, &pEncoder);
    if (FAILED(hr) || !pEncoder) {
        pFrameDecode->Release();
        pDecoder->Release();
        errorMsg = L"WIC 인코더를 생성할 수 없습니다.";
        return false;
    }

    IWICStream* pStream = nullptr;
    hr = pFactory->CreateStream(&pStream);
    if (FAILED(hr) || !pStream) {
        pEncoder->Release();
        pFrameDecode->Release();
        pDecoder->Release();
        errorMsg = L"스트림 생성에 실패했습니다.";
        return false;
    }

    hr = pStream->InitializeFromFilename(tempPath.c_str(), GENERIC_WRITE);
    if (FAILED(hr)) {
        pStream->Release();
        pEncoder->Release();
        pFrameDecode->Release();
        pDecoder->Release();
        errorMsg = L"임시 파일을 생성할 수 없습니다.";
        return false;
    }

    hr = pEncoder->Initialize(pStream, WICBitmapEncoderNoCache);
    if (FAILED(hr)) {
        pStream->Release();
        pEncoder->Release();
        pFrameDecode->Release();
        pDecoder->Release();
        DeleteFileW(tempPath.c_str());
        errorMsg = L"인코더 초기화에 실패했습니다.";
        return false;
    }

    IWICBitmapFrameEncode* pFrameEncode = nullptr;
    IPropertyBag2* pPropertyBag = nullptr;
    hr = pEncoder->CreateNewFrame(&pFrameEncode, &pPropertyBag);
    if (FAILED(hr) || !pFrameEncode) {
        pStream->Release();
        pEncoder->Release();
        pFrameDecode->Release();
        pDecoder->Release();
        DeleteFileW(tempPath.c_str());
        errorMsg = L"새 프레임을 생성할 수 없습니다.";
        return false;
    }

    // 고품질 JPEG 설정
    if (pPropertyBag) {
        PROPBAG2 option = { 0 };
        option.pstrName = (LPOLESTR)L"ImageQuality";
        VARIANT varValue;
        VariantInit(&varValue);
        varValue.vt = VT_R4;
        varValue.fltVal = 0.95f; // 95% 고품질 유지
        pPropertyBag->Write(1, &option, &varValue);
    }

    hr = pFrameEncode->Initialize(pPropertyBag);
    if (FAILED(hr)) {
        if (pPropertyBag) pPropertyBag->Release();
        pFrameEncode->Release();
        pStream->Release();
        pEncoder->Release();
        pFrameDecode->Release();
        pDecoder->Release();
        DeleteFileW(tempPath.c_str());
        errorMsg = L"프레임 초기화에 실패했습니다.";
        return false;
    }

    // 메타데이터 복사 및 수정
    IWICMetadataBlockWriter* pBlockWriter = nullptr;
    IWICMetadataBlockReader* pBlockReader = nullptr;
    if (SUCCEEDED(pFrameEncode->QueryInterface(IID_PPV_ARGS(&pBlockWriter))) &&
        SUCCEEDED(pFrameDecode->QueryInterface(IID_PPV_ARGS(&pBlockReader)))) {
        pBlockWriter->InitializeFromBlockReader(pBlockReader);
    }

    // 메타데이터 쿼리 라이터
    IWICMetadataQueryWriter* pQueryWriter = nullptr;
    if (SUCCEEDED(pFrameEncode->GetMetadataQueryWriter(&pQueryWriter)) && pQueryWriter) {
        PROPVARIANT pv;

        // 1. 촬영 일시 수정
        if (!inData.dateTimeOriginal.empty()) {
            std::wstring saveDate = FormatExifDateForSave(inData.dateTimeOriginal);
            PropVariantInit(&pv);
            pv.vt = VT_LPSTR;
            int len = WideCharToMultiByte(CP_ACP, 0, saveDate.c_str(), -1, nullptr, 0, nullptr, nullptr);
            std::string mbDate(len, '\0');
            WideCharToMultiByte(CP_ACP, 0, saveDate.c_str(), -1, &mbDate[0], len, nullptr, nullptr);
            pv.pszVal = (LPSTR)mbDate.c_str();
            pQueryWriter->SetMetadataByName(L"/app1/ifd/exif/{ushort=36867}", &pv);
            pQueryWriter->SetMetadataByName(L"/app1/ifd/{ushort=306}", &pv);
        }

        // 2. 카메라 모델 수정
        if (!inData.cameraModel.empty()) {
            PropVariantInit(&pv);
            pv.vt = VT_LPSTR;
            int len = WideCharToMultiByte(CP_ACP, 0, inData.cameraModel.c_str(), -1, nullptr, 0, nullptr, nullptr);
            std::string mbModel(len, '\0');
            WideCharToMultiByte(CP_ACP, 0, inData.cameraModel.c_str(), -1, &mbModel[0], len, nullptr, nullptr);
            pv.pszVal = (LPSTR)mbModel.c_str();
            pQueryWriter->SetMetadataByName(L"/app1/ifd/{ushort=272}", &pv);
        }

        // 3. 사진 설명 수정
        if (!inData.imageDescription.empty()) {
            PropVariantInit(&pv);
            pv.vt = VT_LPSTR;
            int len = WideCharToMultiByte(CP_ACP, 0, inData.imageDescription.c_str(), -1, nullptr, 0, nullptr, nullptr);
            std::string mbDesc(len, '\0');
            WideCharToMultiByte(CP_ACP, 0, inData.imageDescription.c_str(), -1, &mbDesc[0], len, nullptr, nullptr);
            pv.pszVal = (LPSTR)mbDesc.c_str();
            pQueryWriter->SetMetadataByName(L"/app1/ifd/{ushort=270}", &pv);
        }

        // 4. 작가/저작자 수정
        if (!inData.artist.empty()) {
            PropVariantInit(&pv);
            pv.vt = VT_LPSTR;
            int len = WideCharToMultiByte(CP_ACP, 0, inData.artist.c_str(), -1, nullptr, 0, nullptr, nullptr);
            std::string mbArtist(len, '\0');
            WideCharToMultiByte(CP_ACP, 0, inData.artist.c_str(), -1, &mbArtist[0], len, nullptr, nullptr);
            pv.pszVal = (LPSTR)mbArtist.c_str();
            pQueryWriter->SetMetadataByName(L"/app1/ifd/{ushort=315}", &pv);
        }

        pQueryWriter->Release();
    }

    if (pBlockReader) pBlockReader->Release();
    if (pBlockWriter) pBlockWriter->Release();

    // 원본 픽셀 데이터 전달 및 커밋
    hr = pFrameEncode->WriteSource(pFrameDecode, nullptr);
    if (SUCCEEDED(hr)) {
        hr = pFrameEncode->Commit();
    }
    if (SUCCEEDED(hr)) {
        hr = pEncoder->Commit();
    }

    if (pPropertyBag) pPropertyBag->Release();
    pFrameEncode->Release();
    pStream->Release();
    pEncoder->Release();
    pFrameDecode->Release();
    pDecoder->Release();

    if (FAILED(hr)) {
        DeleteFileW(tempPath.c_str());
        errorMsg = L"인코딩 데이터를 파일에 쓰는 데 실패했습니다.";
        return false;
    }

    // 트랜잭션 안전 원본 파일 교체
    // ImageEngine 캐시 비우기 (새 파일 로드를 위해)
    ImageEngine::Instance().ClearCache();

    if (!ReplaceFileW(filePath.c_str(), tempPath.c_str(), nullptr, 0, nullptr, nullptr)) {
        // Fallback: Delete and Move
        DeleteFileW(filePath.c_str());
        if (!MoveFileW(tempPath.c_str(), filePath.c_str())) {
            errorMsg = L"원본 파일을 갱신하지 못했습니다. (권한 또는 파일 잠금)";
            return false;
        }
    }

    return true;
}

