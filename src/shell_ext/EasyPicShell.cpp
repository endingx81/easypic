#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wincodec.h>
#include <shlwapi.h>
#include <string>
#include <vector>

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

// 썸네일 비트맵 생성 (최대 130x96)
static HBITMAP CreateThumbnailBitmap(const std::wstring& filePath, UINT& outW, UINT& outH, ULONGLONG& outSize) {
    outW = 0;
    outH = 0;
    outSize = 0;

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

    // 썸네일 목표 크기 계산 (최대 130x96, 비율 유지)
    int maxThumbW = 130;
    int maxThumbH = 96;
    float scale = (std::min)((float)maxThumbW / outW, (float)maxThumbH / outH);
    int thumbW = (std::max)(1, (int)(outW * scale));
    int thumbH = (std::max)(1, (int)(outH * scale));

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
                // 알파 채널을 255(완전 불투명)로 보정하여 DWM 투명 처리 버그 방지
                BYTE* pPixel = (BYTE*)pBits;
                for (int y = 0; y < thumbH; ++y) {
                    for (int x = 0; x < thumbW; ++x) {
                        pPixel[3] = 0xFF; // Alpha = 255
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

// EasyPic.exe 실행 경로 구하기
static std::wstring GetEasyPicExePath() {
    wchar_t path[MAX_PATH] = { 0 };
    GetModuleFileNameW(g_hInst, path, MAX_PATH);
    PathRemoveFileSpecW(path);
    PathAppendW(path, L"EasyPic.exe");
    if (PathFileExistsW(path)) return path;

    // 만약 dll과 같은 폴더에 없으면 레지스트리 App Paths에서 확인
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

// COM Shell Extension Class
class EasyPicContextMenu : public IShellExtInit, public IContextMenu {
public:
    EasyPicContextMenu() : m_cRef(1), m_hThumbBmp(nullptr), m_origW(0), m_origH(0), m_fileSize(0) {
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

        // 썸네일 비트맵 생성
        if (!m_hThumbBmp) {
            m_hThumbBmp = CreateThumbnailBitmap(m_filePath, m_origW, m_origH, m_fileSize);
        }

        UINT idCmd = idCmdFirst;

        // 1. 구분선 삽입
        InsertMenuW(hmenu, indexMenu++, MF_BYPOSITION | MF_SEPARATOR, 0, nullptr);

        // 2. 메인 썸네일 미리보기 메뉴 항목
        std::wstring fileName = PathFindFileNameW(m_filePath.c_str());
        std::wstring mainTitle = L" " + fileName;

        MENUITEMINFOW miiThumb = { sizeof(MENUITEMINFOW) };
        miiThumb.fMask = MIIM_ID | MIIM_STRING | MIIM_FTYPE;
        miiThumb.fType = MFT_STRING;
        miiThumb.wID = idCmd++;
        miiThumb.dwTypeData = (LPWSTR)mainTitle.c_str();

        if (m_hThumbBmp) {
            miiThumb.fMask |= MIIM_BITMAP;
            miiThumb.hbmpItem = m_hThumbBmp; // 실제 썸네일 이미지 연결!
        }

        InsertMenuItemW(hmenu, indexMenu++, TRUE, &miiThumb);

        // 3. 사진 해상도 및 용량 정보 항목 (클릭 시에도 열림)
        wchar_t infoBuf[128] = { 0 };
        std::wstring szStr = FormatFileSize(m_fileSize);
        if (m_origW > 0 && m_origH > 0) {
            swprintf_s(infoBuf, L"    %u × %u  (%s) - EasyPic으로 보기", m_origW, m_origH, szStr.c_str());
        } else {
            swprintf_s(infoBuf, L"    %s - EasyPic으로 보기", szStr.c_str());
        }

        MENUITEMINFOW miiInfo = { sizeof(MENUITEMINFOW) };
        miiInfo.fMask = MIIM_ID | MIIM_STRING | MIIM_FTYPE;
        miiInfo.fType = MFT_STRING;
        miiInfo.wID = idCmd++;
        miiInfo.dwTypeData = infoBuf;
        InsertMenuItemW(hmenu, indexMenu++, TRUE, &miiInfo);

        // 4. 구분선 삽입
        InsertMenuW(hmenu, indexMenu++, MF_BYPOSITION | MF_SEPARATOR, 0, nullptr);

        return MAKE_HRESULT(SEVERITY_SUCCESS, 0, (idCmd - idCmdFirst));
    }

    STDMETHODIMP InvokeCommand(LPCMINVOKECOMMANDINFO pici) override {
        if (!pici) return E_INVALIDARG;

        // 메뉴 항목이 클릭되었을 때 EasyPic.exe 실행
        std::wstring exePath = GetEasyPicExePath();
        std::wstring params = L"\"" + m_filePath + L"\"";

        SHELLEXECUTEINFOW sei = { sizeof(SHELLEXECUTEINFOW) };
        sei.fMask = SEE_MASK_FLAG_NO_UI;
        sei.lpFile = exePath.c_str();
        sei.lpParameters = params.c_str();
        sei.nShow = SW_MAXIMIZE; // 최대화로 열기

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

private:
    LONG m_cRef;
    std::wstring m_filePath;
    HBITMAP m_hThumbBmp;
    UINT m_origW;
    UINT m_origH;
    ULONGLONG m_fileSize;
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
