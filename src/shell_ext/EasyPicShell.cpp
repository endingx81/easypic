#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wincodec.h>
#include <shlwapi.h>
#include <string>
#include <vector>
#include <algorithm>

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

// 썸네일 비트맵 생성 (최대 가로 130px, 최대 세로 82px)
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

    IWICBitmapDecoder* pDecoder = nullptr;
    hr = pFactory->CreateDecoderFromFilename(filePath.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &pDecoder);
    if (FAILED(hr) || !pDecoder) {
        pFactory->Release();
        return nullptr;
    }

    IWICBitmapFrameDecode* pFrame = nullptr;
    hr = pDecoder->GetFrame(0, &pFrame);
    if (FAILED(hr) || !pFrame) {
        pDecoder->Release();
        pFactory->Release();
        return nullptr;
    }

    pFrame->GetSize(&outW, &outH);
    if (outW == 0 || outH == 0) {
        pFrame->Release();
        pDecoder->Release();
        pFactory->Release();
        return nullptr;
    }

    // 썸네일 목표 크기 계산 (DPI 스케일링 적용, 기본 130 x 82)
    int maxThumbW = MulDiv(130, dpi, 96);
    int maxThumbH = MulDiv(82, dpi, 96);

    float scale = (std::min)((float)maxThumbW / outW, (float)maxThumbH / outH);
    int thumbW = (std::max)(1, (int)(outW * scale));
    int thumbH = (std::max)(1, (int)(outH * scale));
    outThumbW = thumbW;
    outThumbH = thumbH;

    IWICBitmapScaler* pScaler = nullptr;
    hr = pFactory->CreateBitmapScaler(&pScaler);
    if (SUCCEEDED(hr) && pScaler) {
        pScaler->Initialize(pFrame, thumbW, thumbH, WICBitmapInterpolationModeFant);
    }

    IWICFormatConverter* pConverter = nullptr;
    hr = pFactory->CreateFormatConverter(&pConverter);
    if (SUCCEEDED(hr) && pConverter) {
        IWICBitmapSource* pSource = pScaler ? (IWICBitmapSource*)pScaler : (IWICBitmapSource*)pFrame;
        pConverter->Initialize(
            pSource,
            GUID_WICPixelFormat32bppBGRA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeCustom
        );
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
                // 알파 채널을 255(완전 불투명)로 보정
                BYTE* pPixel = (BYTE*)pBits;
                for (int y = 0; y < thumbH; ++y) {
                    for (int x = 0; x < thumbW; ++x) {
                        pPixel[3] = 0xFF;
                        pPixel += 4;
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
    pFrame->Release();
    pDecoder->Release();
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

        // 2. 썸네일 이미지 중앙 배치 및 렌더링
        int thumbAreaTop = MulDiv(8, m_dpi, 96);
        if (m_hThumbBmp && m_thumbW > 0 && m_thumbH > 0) {
            int thumbX = (w - m_thumbW) / 2;
            int thumbY = thumbAreaTop;

            // 썸네일 그림자/외곽선 (1px 단정한 카드 프레임)
            RECT borderRc = { thumbX - 1, thumbY - 1, thumbX + m_thumbW + 1, thumbY + m_thumbH + 1 };
            HBRUSH hbrBorder = CreateSolidBrush(RGB(190, 190, 190));
            FrameRect(hdcMem, &borderRc, hbrBorder);
            DeleteObject(hbrBorder);

            // 썸네일 비트맵 고속 복사
            HDC hdcThumb = CreateCompatibleDC(hdcMem);
            HBITMAP hOldThumb = (HBITMAP)SelectObject(hdcThumb, m_hThumbBmp);
            BitBlt(hdcMem, thumbX, thumbY, m_thumbW, m_thumbH, hdcThumb, 0, 0, SRCCOPY);
            SelectObject(hdcThumb, hOldThumb);
            DeleteDC(hdcThumb);
        }

        // 3. 텍스트 라벨 렌더링 (일체형 프리뷰 타이포그래피)
        SetBkMode(hdcMem, TRANSPARENT);
        int textY = thumbAreaTop + m_thumbH + MulDiv(7, m_dpi, 96);

        // (1) 파일명 (Bold 9pt)
        HFONT hFontBold = CreateFontW(
            -MulDiv(9, m_dpi, 96), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"맑은 고딕"
        );
        HGDIOBJ oldFont = SelectObject(hdcMem, hFontBold);
        SetTextColor(hdcMem, RGB(25, 25, 25));

        std::wstring fileName = PathFindFileNameW(m_filePath.c_str());
        RECT rcName = { MulDiv(8, m_dpi, 96), textY, w - MulDiv(8, m_dpi, 96), textY + MulDiv(17, m_dpi, 96) };
        DrawTextW(hdcMem, fileName.c_str(), -1, &rcName, DT_CENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        // (2) 해상도 및 용량 정보 (Regular 8.5pt)
        HFONT hFontInfo = CreateFontW(
            -MulDiv(8, m_dpi, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"맑은 고딕"
        );
        SelectObject(hdcMem, hFontInfo);
        SetTextColor(hdcMem, RGB(90, 95, 105));

        wchar_t szInfo[128] = { 0 };
        std::wstring szBytes = FormatFileSize(m_fileSize);
        if (m_origW > 0 && m_origH > 0) {
            swprintf_s(szInfo, L"%u × %u  •  %s", m_origW, m_origH, szBytes.c_str());
        } else {
            swprintf_s(szInfo, L"%s", szBytes.c_str());
        }

        int infoY = textY + MulDiv(18, m_dpi, 96);
        RECT rcInfo = { MulDiv(8, m_dpi, 96), infoY, w - MulDiv(8, m_dpi, 96), infoY + MulDiv(15, m_dpi, 96) };
        DrawTextW(hdcMem, szInfo, -1, &rcInfo, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);

        // (3) "EasyPic으로 크게 보기" 안내 (8pt 블루 텍스트)
        SetTextColor(hdcMem, RGB(0, 102, 204));
        int hintY = infoY + MulDiv(16, m_dpi, 96);
        RECT rcHint = { MulDiv(8, m_dpi, 96), hintY, w - MulDiv(8, m_dpi, 96), hintY + MulDiv(14, m_dpi, 96) };
        DrawTextW(hdcMem, L"클릭하여 EasyPic으로 열기", -1, &rcHint, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(hdcMem, oldFont);
        DeleteObject(hFontBold);
        DeleteObject(hFontInfo);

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
    return RegDeleteTreeW(hRoot, subKey.c_str()) == ERROR_SUCCESS;
}

STDAPI DllRegisterServer() {
    wchar_t dllPath[MAX_PATH] = { 0 };
    GetModuleFileNameW(g_hInst, dllPath, MAX_PATH);

    // 1. CLSID 등록 (HKCU\Software\Classes\CLSID\{...})
    std::wstring clsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + CLSID_EasyPicShellExt_String;
    SetRegString(HKEY_CURRENT_USER, clsidKey, L"", L"EasyPic Shell Context Menu");
    SetRegString(HKEY_CURRENT_USER, clsidKey + L"\\InprocServer32", L"", dllPath);
    SetRegString(HKEY_CURRENT_USER, clsidKey + L"\\InprocServer32", L"ThreadingModel", L"Apartment");

    // 2. SystemFileAssociations\image\ShellEx\ContextMenuHandlers\EasyPic
    SetRegString(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\image\\ShellEx\\ContextMenuHandlers\\EasyPic", L"", CLSID_EasyPicShellExt_String);

    // 3. 지원 포맷 각각의 ShellEx\ContextMenuHandlers 등록
    for (auto ext : g_supportedExts) {
        std::wstring sfaKey = std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + ext + L"\\ShellEx\\ContextMenuHandlers\\EasyPic";
        SetRegString(HKEY_CURRENT_USER, sfaKey, L"", CLSID_EasyPicShellExt_String);

        std::wstring extKey = std::wstring(L"Software\\Classes\\") + ext + L"\\ShellEx\\ContextMenuHandlers\\EasyPic";
        SetRegString(HKEY_CURRENT_USER, extKey, L"", CLSID_EasyPicShellExt_String);
    }

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return S_OK;
}

STDAPI DllUnregisterServer() {
    std::wstring clsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + CLSID_EasyPicShellExt_String;
    DeleteRegTree(HKEY_CURRENT_USER, clsidKey);

    DeleteRegTree(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\image\\ShellEx\\ContextMenuHandlers\\EasyPic");

    for (auto ext : g_supportedExts) {
        std::wstring sfaKey = std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + ext + L"\\ShellEx\\ContextMenuHandlers\\EasyPic";
        DeleteRegTree(HKEY_CURRENT_USER, sfaKey);

        std::wstring extKey = std::wstring(L"Software\\Classes\\") + ext + L"\\ShellEx\\ContextMenuHandlers\\EasyPic";
        DeleteRegTree(HKEY_CURRENT_USER, extKey);
    }

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return S_OK;
}
