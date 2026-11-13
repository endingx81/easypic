#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wincodec.h>
#include <shlwapi.h>
#include <string>
#include <vector>
#include <algorithm>
#include "CustomImageDecoders.h"

#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "shell32.lib")

// {C6362C0B-9764-4CE1-B34D-EASYPICSH001}
static const GUID CLSID_EasyPicShellExt = 
{ 0xc6362c0b, 0x9764, 0x4ce1, { 0xb3, 0x4d, 0xea, 0x59, 0x70, 0x69, 0x63, 0x01 } };

static const wchar_t* CLSID_EasyPicShellExt_String = L"{C6362C0B-9764-4CE1-B34D-EA5970696301}";

static HINSTANCE g_hInst = nullptr;
static LONG g_cRefModule = 0;

// 지원 이미지 확장자 목록
static const wchar_t* g_supportedExts[] = {
    L".jpg", L".jpeg", L".jpe", L".jfif", L".png", L".gif", L".bmp", L".dib",
    L".webp", L".tiff", L".tif", L".ico", L".cur",
    L".heic", L".heif", L".avif", L".jxl",
    L".tga", L".targa", L".psd", L".hdr", L".dds", L".pcx",
    L".ppm", L".pgm", L".pbm", L".pnm", L".pam",
    L".dng", L".cr2", L".cr3", L".nef", L".arw", L".rw2", L".pef", L".orf", L".raf", L".srw"
};

static bool IsSupportedImage(const std::wstring& path) {
    LPCWSTR ext = PathFindExtensionW(path.c_str());
    if (!ext || !*ext) return false;
    for (auto sExt : g_supportedExts) {
        if (_wcsicmp(ext, sExt) == 0) return true;
    }
    return false;
}

static std::wstring FormatFileSize(ULONGLONG bytes) {
    wchar_t buf[64];
    StrFormatByteSizeW(bytes, buf, 64);
    return buf;
}

// EasyPic.exe 실행 경로 구하기
static std::wstring GetEasyPicExePath() {
    wchar_t path[MAX_PATH] = { 0 };
    GetModuleFileNameW(g_hInst, path, MAX_PATH);
    PathRemoveFileSpecW(path);
    PathAppendW(path, L"EasyPic.exe");
    if (PathFileExistsW(path)) return path;

    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\EasyPic.exe", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        wchar_t regPath[MAX_PATH] = { 0 };
        DWORD cb = sizeof(regPath);
        if (RegQueryValueExW(hKey, nullptr, nullptr, nullptr, (LPBYTE)regPath, &cb) == ERROR_SUCCESS) {
            RegCloseKey(hKey);
            return regPath;
        }
        RegCloseKey(hKey);
    }

    return L"EasyPic.exe";
}

// 썸네일 비트맵 생성 (최대 가로 228px, 최대 세로 138px, WIC 및 PSD/TGA 등 자체 디코더 완벽 통합)
static HBITMAP CreateThumbnailBitmap(const std::wstring& filePath, UINT& outW, UINT& outH, ULONGLONG& outSize, int& outThumbW, int& outThumbH, int dpi) {
    outW = 0;
    outH = 0;
    outSize = 0;
    outThumbW = 0;
    outThumbH = 0;

    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (GetFileAttributesExW(filePath.c_str(), GetFileExInfoStandard, &fad)) {
        ULARGE_INTEGER li;
        li.LowPart = fad.nFileSizeLow;
        li.HighPart = fad.nFileSizeHigh;
        outSize = li.QuadPart;
    }

    IWICImagingFactory* pFactory = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pFactory));
    if (FAILED(hr) || !pFactory) return nullptr;

    IWICBitmapSource* pOriginalSource = nullptr;
    HBITMAP hCustomBmp = nullptr;

    // 1. PSD, TGA, HDR, DDS, PCX, PNM 등 커스텀 포맷 우선 검사
    if (CustomImageDecoders::IsCustomFormat(filePath)) {
        hCustomBmp = CustomImageDecoders::Decode(filePath, outW, outH);
        if (hCustomBmp && outW > 0 && outH > 0) {
            IWICBitmap* pWicBmp = nullptr;
            hr = pFactory->CreateBitmapFromHBITMAP(hCustomBmp, nullptr, WICBitmapUseAlpha, &pWicBmp);
            if (SUCCEEDED(hr) && pWicBmp) {
                pOriginalSource = pWicBmp;
            }
            DeleteObject(hCustomBmp);
            hCustomBmp = nullptr;
        }
    }

    // 2. 표준 WIC 디코더 시도 (JPG, PNG, GIF, BMP, WEBP, TIFF 등)
    if (!pOriginalSource) {
        IWICBitmapDecoder* pDecoder = nullptr;
        hr = pFactory->CreateDecoderFromFilename(filePath.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &pDecoder);
        if (SUCCEEDED(hr) && pDecoder) {
            IWICBitmapFrameDecode* pFrame = nullptr;
            hr = pDecoder->GetFrame(0, &pFrame);
            if (SUCCEEDED(hr) && pFrame) {
                pFrame->GetSize(&outW, &outH);
                pOriginalSource = pFrame;
            }
            pDecoder->Release();
        }
    }

    // 3. WIC가 실패했을 때 CustomImageDecoders fallback 시도
    if (!pOriginalSource) {
        hCustomBmp = CustomImageDecoders::Decode(filePath, outW, outH);
        if (hCustomBmp && outW > 0 && outH > 0) {
            IWICBitmap* pWicBmp = nullptr;
            hr = pFactory->CreateBitmapFromHBITMAP(hCustomBmp, nullptr, WICBitmapUseAlpha, &pWicBmp);
            if (SUCCEEDED(hr) && pWicBmp) {
                pOriginalSource = pWicBmp;
            }
            DeleteObject(hCustomBmp);
            hCustomBmp = nullptr;
        }
    }

    if (!pOriginalSource || outW == 0 || outH == 0) {
        if (pOriginalSource) pOriginalSource->Release();
        pFactory->Release();
        return nullptr;
    }

    // 4. 썸네일 목표 크기 계산 (텍스트 없이 사진으로 꽉 채우기, 기본 228 x 138)
    int maxThumbW = MulDiv(228, dpi, 96);
    int maxThumbH = MulDiv(138, dpi, 96);

    float scale = (std::min)((float)maxThumbW / outW, (float)maxThumbH / outH);
    int thumbW = (std::max)(1, (int)(outW * scale));
    int thumbH = (std::max)(1, (int)(outH * scale));
    outThumbW = thumbW;
    outThumbH = thumbH;

    IWICBitmapScaler* pScaler = nullptr;
    hr = pFactory->CreateBitmapScaler(&pScaler);
    if (SUCCEEDED(hr) && pScaler) {
        pScaler->Initialize(pOriginalSource, thumbW, thumbH, WICBitmapInterpolationModeFant);
    }

    IWICFormatConverter* pConverter = nullptr;
    hr = pFactory->CreateFormatConverter(&pConverter);
    if (SUCCEEDED(hr) && pConverter) {
        IWICBitmapSource* pSource = pScaler ? (IWICBitmapSource*)pScaler : pOriginalSource;
        hr = pConverter->Initialize(
            pSource,
            GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeCustom
        );
        if (FAILED(hr)) {
            pConverter->Initialize(
                pSource,
                GUID_WICPixelFormat32bppBGRA,
                WICBitmapDitherTypeNone,
                nullptr,
                0.0,
                WICBitmapPaletteTypeCustom
            );
        }
    }

    HBITMAP hBmp = nullptr;
    if (pConverter) {
        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = thumbW;
        bmi.bmiHeader.biHeight = -thumbH; // top-down
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* pBits = nullptr;
        HDC hdc = GetDC(nullptr);
        hBmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &pBits, nullptr, 0);
        ReleaseDC(nullptr, hdc);

        if (hBmp && pBits) {
            UINT stride = thumbW * 4;
            UINT bufSize = stride * thumbH;
            hr = pConverter->CopyPixels(nullptr, stride, bufSize, (BYTE*)pBits);
            if (SUCCEEDED(hr)) {
                // 알파 투명 픽셀이 존재하는지 검사
                bool hasAlpha = false;
                for (int y = 0; y < thumbH; ++y) {
                    const BYTE* row = (const BYTE*)pBits + (y * stride);
                    for (int x = 0; x < thumbW; ++x) {
                        if (row[x * 4 + 3] < 255) {
                            hasAlpha = true;
                            break;
                        }
                    }
                    if (hasAlpha) break;
                }

                if (hasAlpha) {
                    // 체커보드 패턴(8x8 흰색 255 / 연회색 228) 위에 Pre-multiplied Alpha 합성
                    for (int y = 0; y < thumbH; ++y) {
                        BYTE* pPixel = (BYTE*)pBits + (y * stride);
                        for (int x = 0; x < thumbW; ++x) {
                            BYTE a = pPixel[3];
                            if (a < 255) {
                                BYTE bg = (((x / 8) + (y / 8)) % 2 == 0) ? 255 : 228;
                                int invA = 255 - a;
                                pPixel[0] = (BYTE)(pPixel[0] + (bg * invA) / 255); // B
                                pPixel[1] = (BYTE)(pPixel[1] + (bg * invA) / 255); // G
                                pPixel[2] = (BYTE)(pPixel[2] + (bg * invA) / 255); // R
                                pPixel[3] = 0xFF; // 탐색기 메뉴 렌더링을 위해 불투명 처리
                            } else {
                                pPixel[3] = 0xFF;
                            }
                            pPixel += 4;
                        }
                    }
                } else {
                    // 알파 없는 일반 이미지는 0xFF로 일괄 불투명화
                    for (int y = 0; y < thumbH; ++y) {
                        BYTE* pPixel = (BYTE*)pBits + (y * stride);
                        for (int x = 0; x < thumbW; ++x) {
                            pPixel[3] = 0xFF;
                            pPixel += 4;
                        }
                    }
                }
            } else {
                DeleteObject(hBmp);
                hBmp = nullptr;
            }
        }
    }

    if (pConverter) pConverter->Release();
    if (pScaler) pScaler->Release();
    pOriginalSource->Release();
    pFactory->Release();

    return hBmp;
}

// COM Shell Extension Class (IContextMenu3 지원으로 완벽한 Owner-Draw 프리뷰 카드 구현)
class EasyPicContextMenu : public IShellExtInit, public IContextMenu3 {
public:
    EasyPicContextMenu()
        : m_cRef(1), m_hThumbBmp(nullptr), m_origW(0), m_origH(0), m_fileSize(0),
          m_thumbW(0), m_thumbH(0), m_cmdThumbId(0), m_dpi(96) {
        InterlockedIncrement(&g_cRefModule);
    }

    virtual ~EasyPicContextMenu() {
        if (m_hThumbBmp) {
            DeleteObject(m_hThumbBmp);
            m_hThumbBmp = nullptr;
        }
        InterlockedDecrement(&g_cRefModule);
    }

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;

        if (IsEqualIID(riid, IID_IUnknown)) {
            *ppv = static_cast<IShellExtInit*>(this);
        } else if (IsEqualIID(riid, IID_IShellExtInit)) {
            *ppv = static_cast<IShellExtInit*>(this);
        } else if (IsEqualIID(riid, IID_IContextMenu)) {
            *ppv = static_cast<IContextMenu*>(this);
        } else if (IsEqualIID(riid, IID_IContextMenu2)) {
            *ppv = static_cast<IContextMenu2*>(this);
        } else if (IsEqualIID(riid, IID_IContextMenu3)) {
            *ppv = static_cast<IContextMenu3*>(this);
        } else {
            return E_NOINTERFACE;
        }

        AddRef();
        return S_OK;
    }

    STDMETHODIMP_(ULONG) AddRef() override {
        return InterlockedIncrement(&m_cRef);
    }

    STDMETHODIMP_(ULONG) Release() override {
        LONG cRef = InterlockedDecrement(&m_cRef);
        if (cRef == 0) delete this;
        return cRef;
    }

    // IShellExtInit
    STDMETHODIMP Initialize(LPCITEMIDLIST pidlFolder, IDataObject* pdtobj, HKEY hkeyProgID) override {
        if (!pdtobj) return E_INVALIDARG;

        FORMATETC etc = { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        STGMEDIUM medium;
        if (FAILED(pdtobj->GetData(&etc, &medium))) return E_FAIL;

        HDROP hDrop = static_cast<HDROP>(GlobalLock(medium.hGlobal));
        if (!hDrop) {
            ReleaseStgMedium(&medium);
            return E_FAIL;
        }

        UINT fileCount = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
        if (fileCount > 0) {
            wchar_t szFile[MAX_PATH] = { 0 };
            DragQueryFileW(hDrop, 0, szFile, MAX_PATH);
            m_filePath = szFile;
        }

        GlobalUnlock(medium.hGlobal);
        ReleaseStgMedium(&medium);

        if (m_filePath.empty() || !IsSupportedImage(m_filePath)) {
            return E_FAIL;
        }

        return S_OK;
    }

    // IContextMenu
    STDMETHODIMP QueryContextMenu(HMENU hmenu, UINT indexMenu, UINT idCmdFirst, UINT idCmdLast, UINT uFlags) override {
        if (m_filePath.empty()) return MAKE_HRESULT(SEVERITY_SUCCESS, 0, 0);
        if (uFlags & (CMF_DEFAULTONLY | CMF_VERBSONLY)) return MAKE_HRESULT(SEVERITY_SUCCESS, 0, 0);

        // 현재 화면 DPI 확인
        HDC hdcScreen = GetDC(nullptr);
        m_dpi = GetDeviceCaps(hdcScreen, LOGPIXELSX);
        ReleaseDC(nullptr, hdcScreen);
        if (m_dpi < 96) m_dpi = 96;

        // 썸네일 비트맵 생성 (DPI 비례 고화질)
        if (!m_hThumbBmp) {
            m_hThumbBmp = CreateThumbnailBitmap(m_filePath, m_origW, m_origH, m_fileSize, m_thumbW, m_thumbH, m_dpi);
        }

        m_cmdThumbId = idCmdFirst;

        // 1. 구분선
        InsertMenuW(hmenu, indexMenu++, MF_BYPOSITION | MF_SEPARATOR, 0, nullptr);

        // 2. 오너드로우 프리뷰 카드 아이템 삽입 (완벽한 일체형 카드 위젯)
        MENUITEMINFOW miiCard = { sizeof(MENUITEMINFOW) };
        miiCard.fMask = MIIM_ID | MIIM_FTYPE | MIIM_DATA;
        miiCard.fType = MFT_OWNERDRAW;
        miiCard.wID = m_cmdThumbId;
        miiCard.dwItemData = reinterpret_cast<ULONG_PTR>(this);
        InsertMenuItemW(hmenu, indexMenu++, TRUE, &miiCard);

        // 3. 구분선
        InsertMenuW(hmenu, indexMenu++, MF_BYPOSITION | MF_SEPARATOR, 0, nullptr);

        return MAKE_HRESULT(SEVERITY_SUCCESS, 0, 1);
    }

    STDMETHODIMP InvokeCommand(LPCMINVOKECOMMANDINFO pici) override {
        if (!pici) return E_INVALIDARG;

        // 메뉴 항목 클릭 시 EasyPic.exe 최대화 실행
        std::wstring exePath = GetEasyPicExePath();
        std::wstring params = L"\"" + m_filePath + L"\"";

        SHELLEXECUTEINFOW sei = { sizeof(SHELLEXECUTEINFOW) };
        sei.cbSize = sizeof(SHELLEXECUTEINFOW);
        sei.fMask = SEE_MASK_FLAG_NO_UI;
        sei.lpFile = exePath.c_str();
        sei.lpParameters = params.c_str();
        sei.nShow = SW_MAXIMIZE;

        if (ShellExecuteExW(&sei)) {
            return S_OK;
        }

        return E_FAIL;
    }

    STDMETHODIMP GetCommandString(UINT_PTR idCmd, UINT uType, UINT* pReserved, LPSTR pszName, UINT cchMax) override {
        if (uType == GCS_VERBW) {
            wcscpy_s(reinterpret_cast<LPWSTR>(pszName), cchMax, L"openWithEasyPic");
            return S_OK;
        } else if (uType == GCS_HELPTEXTW) {
            wcscpy_s(reinterpret_cast<LPWSTR>(pszName), cchMax, L"EasyPic으로 이미지를 전체 화면으로 봅니다.");
            return S_OK;
        }
        return E_INVALIDARG;
    }

    // IContextMenu2
    STDMETHODIMP HandleMenuMsg(UINT uMsg, WPARAM wParam, LPARAM lParam) override {
        LRESULT res = 0;
        return HandleMenuMsg2(uMsg, wParam, lParam, &res);
    }

    // IContextMenu3 (WM_MEASUREITEM 및 WM_DRAWITEM 처리로 시원하고 넓은 전용 카드 공간 확보)
    STDMETHODIMP HandleMenuMsg2(UINT uMsg, WPARAM wParam, LPARAM lParam, LRESULT* plResult) override {
        if (plResult) *plResult = 0;

        switch (uMsg) {
        case WM_MEASUREITEM: {
            MEASUREITEMSTRUCT* pMis = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (pMis && pMis->CtlType == ODT_MENU && pMis->itemID == m_cmdThumbId) {
                // 너비 240px, 높이 150px (DPI 비례 확장) 넉넉한 전용 공간 확보!
                pMis->itemWidth = MulDiv(240, m_dpi, 96);
                pMis->itemHeight = MulDiv(150, m_dpi, 96);
                if (plResult) *plResult = TRUE;
                return S_OK;
            }
            break;
        }
        case WM_DRAWITEM: {
            DRAWITEMSTRUCT* pDis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (pDis && pDis->CtlType == ODT_MENU && pDis->itemID == m_cmdThumbId) {
                DrawOwnerPreviewCard(pDis);
                if (plResult) *plResult = TRUE;
                return S_OK;
            }
            break;
        }
        }
        return S_OK;
    }

private:
    void DrawOwnerPreviewCard(DRAWITEMSTRUCT* pDis) {
        HDC hdc = pDis->hDC;
        RECT rc = pDis->rcItem;
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;

        // 더블 버퍼링 메모리 DC 생성
        HDC hdcMem = CreateCompatibleDC(hdc);
        HBITMAP hBmpMem = CreateCompatibleBitmap(hdc, w, h);
        HBITMAP hOldBmp = (HBITMAP)SelectObject(hdcMem, hBmpMem);

        RECT memRc = { 0, 0, w, h };
        bool isSelected = (pDis->itemState & ODS_SELECTED) != 0;

        // 1. 배경 렌더링
        COLORREF clrBg = GetSysColor(COLOR_MENU);
        HBRUSH hbrBg = CreateSolidBrush(clrBg);
        FillRect(hdcMem, &memRc, hbrBg);
        DeleteObject(hbrBg);

        // 호버/선택 시 Windows 11 스타일 부드러운 라운드 하이라이트 박스
        if (isSelected) {
            RECT hlRc = memRc;
            InflateRect(&hlRc, -2, -2);
            HBRUSH hbrHl = CreateSolidBrush(RGB(222, 237, 250)); // 부드러운 스카이블루
            HPEN hpenHl = CreatePen(PS_SOLID, 1, RGB(120, 180, 240));
            HGDIOBJ oldBr = SelectObject(hdcMem, hbrHl);
            HGDIOBJ oldPen = SelectObject(hdcMem, hpenHl);
            RoundRect(hdcMem, hlRc.left, hlRc.top, hlRc.right, hlRc.bottom, 8, 8);
            SelectObject(hdcMem, oldBr);
            SelectObject(hdcMem, oldPen);
            DeleteObject(hbrHl);
            DeleteObject(hpenHl);
        }

        // 2. 썸네일 이미지 중앙 배치 및 렌더링 (텍스트 없이 순수 사진으로 꽉 채움)
        if (m_hThumbBmp && m_thumbW > 0 && m_thumbH > 0) {
            int thumbX = (w - m_thumbW) / 2;
            int thumbY = (h - m_thumbH) / 2;

            // 썸네일 외곽선 (선택 시 블루 하이라이트, 비선택 시 단정한 실버 그레이)
            RECT borderRc = { thumbX - 1, thumbY - 1, thumbX + m_thumbW + 1, thumbY + m_thumbH + 1 };
            COLORREF borderClr = isSelected ? RGB(0, 120, 215) : RGB(180, 180, 180);
            HBRUSH hbrBorder = CreateSolidBrush(borderClr);
            FrameRect(hdcMem, &borderRc, hbrBorder);
            DeleteObject(hbrBorder);

            // 썸네일 비트맵 고속 복사
            HDC hdcThumb = CreateCompatibleDC(hdcMem);
            HBITMAP hOldThumb = (HBITMAP)SelectObject(hdcThumb, m_hThumbBmp);
            BitBlt(hdcMem, thumbX, thumbY, m_thumbW, m_thumbH, hdcThumb, 0, 0, SRCCOPY);
            SelectObject(hdcThumb, hOldThumb);
            DeleteDC(hdcThumb);
        }

        // 화면 DC로 일괄 전송 (깜빡임 제로)
        BitBlt(hdc, rc.left, rc.top, w, h, hdcMem, 0, 0, SRCCOPY);

        SelectObject(hdcMem, hOldBmp);
        DeleteObject(hBmpMem);
        DeleteDC(hdcMem);
    }

private:
    LONG m_cRef;
    std::wstring m_filePath;
    HBITMAP m_hThumbBmp;
    UINT m_origW;
    UINT m_origH;
    ULONGLONG m_fileSize;
    int m_thumbW;
    int m_thumbH;
    UINT m_cmdThumbId;
    int m_dpi;
};

// ClassFactory
class EasyPicClassFactory : public IClassFactory {
public:
    EasyPicClassFactory() : m_cRef(1) {}

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;

        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IClassFactory)) {
            *ppv = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override {
        return InterlockedIncrement(&m_cRef);
    }

    STDMETHODIMP_(ULONG) Release() override {
        LONG cRef = InterlockedDecrement(&m_cRef);
        if (cRef == 0) delete this;
        return cRef;
    }

    STDMETHODIMP CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppv) override {
        if (pUnkOuter) return CLASS_E_NOAGGREGATION;
        EasyPicContextMenu* pExt = new (std::nothrow) EasyPicContextMenu();
        if (!pExt) return E_OUTOFMEMORY;
        HRESULT hr = pExt->QueryInterface(riid, ppv);
        pExt->Release();
        return hr;
    }

    STDMETHODIMP LockServer(BOOL fLock) override {
        if (fLock) InterlockedIncrement(&g_cRefModule);
        else InterlockedDecrement(&g_cRefModule);
        return S_OK;
    }

private:
    LONG m_cRef;
};

// COM DLL Exports
BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        g_hInst = hinstDLL;
        DisableThreadLibraryCalls(hinstDLL);
    }
    return TRUE;
}

STDAPI DllCanUnloadNow() {
    return (g_cRefModule == 0) ? S_OK : S_FALSE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;

    if (IsEqualCLSID(rclsid, CLSID_EasyPicShellExt)) {
        EasyPicClassFactory* pFactory = new (std::nothrow) EasyPicClassFactory();
        if (!pFactory) return E_OUTOFMEMORY;
        HRESULT hr = pFactory->QueryInterface(riid, ppv);
        pFactory->Release();
        return hr;
    }

    return CLASS_E_CLASSNOTAVAILABLE;
}

static bool SetRegString(HKEY hRoot, const std::wstring& subKey, const std::wstring& valName, const std::wstring& data) {
    HKEY hKey = nullptr;
    LSTATUS status = RegCreateKeyExW(hRoot, subKey.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hKey, nullptr);
    if (status != ERROR_SUCCESS) return false;
    LPCWSTR name = valName.empty() ? nullptr : valName.c_str();
    status = RegSetValueExW(hKey, name, 0, REG_SZ, (const BYTE*)data.c_str(), (DWORD)((data.length() + 1) * sizeof(wchar_t)));
    RegCloseKey(hKey);
    return status == ERROR_SUCCESS;
}

static bool DeleteRegTree(HKEY hRoot, const std::wstring& subKey) {
    RegDeleteTreeW(hRoot, subKey.c_str());
    return RegDeleteKeyW(hRoot, subKey.c_str()) == ERROR_SUCCESS;
}

static void NotifyShellRefresh() {
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST | SHCNF_FLUSHNOWAIT, nullptr, nullptr);
    DWORD_PTR dwResult = 0;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"Environment", SMTO_ABORTIFHUNG, 200, &dwResult);
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"ShellState", SMTO_ABORTIFHUNG, 200, &dwResult);
}

STDAPI DllRegisterServer() {
    wchar_t dllPath[MAX_PATH] = { 0 };
    GetModuleFileNameW(g_hInst, dllPath, MAX_PATH);

    // 1. CLSID 등록 (HKCU\Software\Classes\CLSID\{...})
    std::wstring clsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + CLSID_EasyPicShellExt_String;
    SetRegString(HKEY_CURRENT_USER, clsidKey, L"", L"EasyPic Shell Context Menu");
    SetRegString(HKEY_CURRENT_USER, clsidKey + L"\\InprocServer32", L"", dllPath);
    SetRegString(HKEY_CURRENT_USER, clsidKey + L"\\InprocServer32", L"ThreadingModel", L"Apartment");

    // 2. Shell Extensions Approved 등록 (Windows 셸 보안 정책 즉각 승인)
    SetRegString(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Shell Extensions\\Approved", CLSID_EasyPicShellExt_String, L"EasyPic Shell Extension");

    // 3. HKCU\Software\Classes\*\ShellEx\ContextMenuHandlers\EasyPic (탐색기 재시작 없이 0초 즉시 로드)
    SetRegString(HKEY_CURRENT_USER, L"Software\\Classes\\*\\ShellEx\\ContextMenuHandlers\\EasyPic", L"", CLSID_EasyPicShellExt_String);

    // 4. SystemFileAssociations\image\ShellEx\ContextMenuHandlers\EasyPic
    SetRegString(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\image\\ShellEx\\ContextMenuHandlers\\EasyPic", L"", CLSID_EasyPicShellExt_String);

    // 5. 지원 포맷 각각의 ShellEx\ContextMenuHandlers 등록
    for (auto ext : g_supportedExts) {
        std::wstring sfaKey = std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + ext + L"\\ShellEx\\ContextMenuHandlers\\EasyPic";
        SetRegString(HKEY_CURRENT_USER, sfaKey, L"", CLSID_EasyPicShellExt_String);

        std::wstring extKey = std::wstring(L"Software\\Classes\\") + ext + L"\\ShellEx\\ContextMenuHandlers\\EasyPic";
        SetRegString(HKEY_CURRENT_USER, extKey, L"", CLSID_EasyPicShellExt_String);
    }

    NotifyShellRefresh();
    return S_OK;
}

STDAPI DllUnregisterServer() {
    std::wstring clsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + CLSID_EasyPicShellExt_String;
    DeleteRegTree(HKEY_CURRENT_USER, clsidKey);

    // Approved 키 값 삭제
    HKEY hAppKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Shell Extensions\\Approved", 0, KEY_SET_VALUE, &hAppKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hAppKey, CLSID_EasyPicShellExt_String);
        RegCloseKey(hAppKey);
    }

    DeleteRegTree(HKEY_CURRENT_USER, L"Software\\Classes\\*\\ShellEx\\ContextMenuHandlers\\EasyPic");
    DeleteRegTree(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\image\\ShellEx\\ContextMenuHandlers\\EasyPic");

    for (auto ext : g_supportedExts) {
        std::wstring sfaKey = std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + ext + L"\\ShellEx\\ContextMenuHandlers\\EasyPic";
        DeleteRegTree(HKEY_CURRENT_USER, sfaKey);

        std::wstring extKey = std::wstring(L"Software\\Classes\\") + ext + L"\\ShellEx\\ContextMenuHandlers\\EasyPic";
        DeleteRegTree(HKEY_CURRENT_USER, extKey);
    }

    NotifyShellRefresh();
    return S_OK;
}
