#include "FileAssociation.h"

std::wstring FileAssociation::GetExecutablePath() {
    wchar_t path[MAX_PATH] = { 0 };
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return path;
}

std::wstring FileAssociation::GetExecutableDir() {
    std::wstring path = GetExecutablePath();
    wchar_t buf[MAX_PATH] = { 0 };
    wcscpy_s(buf, path.c_str());
    PathRemoveFileSpecW(buf);
    return buf;
}

std::vector<ExtensionItem> FileAssociation::GetSupportedExtensions() {
    std::vector<ExtensionItem> list = {
        // 웹 및 표준 사진 포맷
        { L".jpg",   L"JPEG 이미지", false },
        { L".jpeg",  L"JPEG 이미지", false },
        { L".jpe",   L"JPEG 이미지", false },
        { L".jfif",  L"JPEG JFIF 이미지", false },
        { L".png",   L"PNG 무손실 네트워크 그래픽스", false },
        { L".gif",   L"GIF 애니메이션 이미지", false },
        { L".bmp",   L"Windows 표준 비트맵", false },
        { L".dib",   L"장치 독립 비트맵 (DIB)", false },
        { L".webp",  L"Google WebP 이미지", false },
        { L".tiff",  L"TIFF 고화질 사진", false },
        { L".tif",   L"TIFF 고화질 사진", false },
        { L".ico",   L"Windows 아이콘 파일", false },
        { L".cur",   L"Windows 커서 파일", false },

        // 차세대 고효율 포맷
        { L".heic",  L"HEIC 고효율 이미지", false },
        { L".heif",  L"HEIF 이미지", false },
        { L".avif",  L"AVIF 이미지", false },
        { L".jxl",   L"JPEG XL 차세대 포맷", false },

        // 그래픽 / 게임 / 디자인 포맷
        { L".tga",   L"Truevision TGA 그래픽", false },
        { L".targa", L"Truevision TGA 그래픽", false },
        { L".psd",   L"Adobe Photoshop 문서", false },
        { L".hdr",   L"Radiance HDR 고동적범위 이미지", false },
        { L".dds",   L"DirectDraw Surface 텍스처", false },
        { L".pcx",   L"ZSoft PCX 이미지", false },

        // Netpbm 포맷
        { L".ppm",   L"Portable Pixmap (PPM)", false },
        { L".pgm",   L"Portable Graymap (PGM)", false },
        { L".pbm",   L"Portable Bitmap (PBM)", false },
        { L".pnm",   L"Portable Anymap (PNM)", false },
        { L".pam",   L"Portable Arbitrary Map (PAM)", false },

        // 디지털 카메라 RAW 포맷
        { L".dng",   L"Adobe 디지털 네거티브 RAW", false },
        { L".cr2",   L"Canon RAW v2", false },
        { L".cr3",   L"Canon RAW v3", false },
        { L".nef",   L"Nikon Electronic Format RAW", false },
        { L".arw",   L"Sony Alpha RAW", false },
        { L".rw2",   L"Panasonic Lumix RAW", false },
        { L".pef",   L"Pentax RAW", false },
        { L".orf",   L"Olympus RAW", false },
        { L".raf",   L"Fujifilm RAW", false },
        { L".srw",   L"Samsung RAW", false }
    };

    for (auto& item : list) {
        item.registered = IsExtensionRegistered(item.ext);
    }

    return list;
}

static bool SetRegValueString(HKEY hRoot, const std::wstring& subKey, const std::wstring& valueName, const std::wstring& data) {
    HKEY hKey = nullptr;
    LSTATUS status = RegCreateKeyExW(hRoot, subKey.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hKey, nullptr);
    if (status != ERROR_SUCCESS) return false;

    LPCWSTR valName = valueName.empty() ? nullptr : valueName.c_str();
    status = RegSetValueExW(hKey, valName, 0, REG_SZ, (const BYTE*)data.c_str(), (DWORD)((data.length() + 1) * sizeof(wchar_t)));
    RegCloseKey(hKey);
    return status == ERROR_SUCCESS;
}

static bool DeleteRegKeyRecursive(HKEY hRoot, const std::wstring& subKey) {
    RegDeleteTreeW(hRoot, subKey.c_str());
    return RegDeleteKeyW(hRoot, subKey.c_str()) == ERROR_SUCCESS;
}

void FileAssociation::NotifyShellRefresh() {
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

bool FileAssociation::IsShellContextMenuRegistered() {
    const wchar_t* clsidStr = L"{C6362C0B-9764-4CE1-B34D-EA5970696301}";
    HKEY hKey = nullptr;
    std::wstring clsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + clsidStr + L"\\InprocServer32";
    bool hasClsid = (RegOpenKeyExW(HKEY_CURRENT_USER, clsidKey.c_str(), 0, KEY_READ, &hKey) == ERROR_SUCCESS);
    if (hKey) RegCloseKey(hKey);

    hKey = nullptr;
    bool hasHandler = (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\image\\ShellEx\\ContextMenuHandlers\\EasyPic", 0, KEY_READ, &hKey) == ERROR_SUCCESS);
    if (hKey) RegCloseKey(hKey);

    if (hasClsid && hasHandler) return true;

    hKey = nullptr;
    bool hasFallback = (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\image\\shell\\EasyPic", 0, KEY_READ, &hKey) == ERROR_SUCCESS);
    if (hKey) RegCloseKey(hKey);
    return hasFallback;
}

bool FileAssociation::RegisterShellContextMenu(bool notify) {
    std::wstring exePath = GetExecutablePath();
    std::wstring exeDir = GetExecutableDir();
    std::wstring dllPath = exeDir + L"\\EasyPicShell.dll";
    const wchar_t* clsidStr = L"{C6362C0B-9764-4CE1-B34D-EA5970696301}";

    bool hasDll = (PathFileExistsW(dllPath.c_str()) != FALSE);

    if (hasDll) {
        // 1. 기존 구버전 전역(*) 핸들러 정리 (비이미지 파일 우클릭 시 불필요한 DLL 로드 방지)
        DeleteRegKeyRecursive(HKEY_CURRENT_USER, L"Software\\Classes\\*\\ShellEx\\ContextMenuHandlers\\EasyPic");

        // 2. Shell Extensions Approved 등록 (Windows 셸 보안 정책 즉각 승인)
        SetRegValueString(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Shell Extensions\\Approved", clsidStr, L"EasyPic Shell Extension");

        // 탐색기 우클릭 메뉴에서 불필요한 Windows 기본 이미지 회전("오른쪽으로 회전", "왼쪽으로 회전") 메뉴 차단/삭제
        SetRegValueString(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Shell Extensions\\Blocked", L"{FFE2A43C-56B9-4bf5-9A79-CC6D4285608A}", L"Windows Photo Viewer Image Verbs (Rotate)");

        // 3. EasyPicShell.dll COM InProcServer 레지스트리 등록
        std::wstring clsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + clsidStr;
        SetRegValueString(HKEY_CURRENT_USER, clsidKey, L"", L"EasyPic Shell Context Menu");
        SetRegValueString(HKEY_CURRENT_USER, clsidKey + L"\\InprocServer32", L"", dllPath);
        SetRegValueString(HKEY_CURRENT_USER, clsidKey + L"\\InprocServer32", L"ThreadingModel", L"Apartment");

        // 4. 이미지 공통 및 전체 지원 확장자에 대해 ContextMenuHandlers 등록
        SetRegValueString(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\image\\ShellEx\\ContextMenuHandlers\\EasyPic", L"", clsidStr);

        auto allExts = GetSupportedExtensions();
        for (const auto& item : allExts) {
            std::wstring sfaShellEx = L"Software\\Classes\\SystemFileAssociations\\" + item.ext + L"\\ShellEx\\ContextMenuHandlers\\EasyPic";
            SetRegValueString(HKEY_CURRENT_USER, sfaShellEx, L"", clsidStr);

            std::wstring extShellEx = L"Software\\Classes\\" + item.ext + L"\\ShellEx\\ContextMenuHandlers\\EasyPic";
            SetRegValueString(HKEY_CURRENT_USER, extShellEx, L"", clsidStr);

            // 셸 확장 DLL이 있으므로, 중복되거나 거슬리는 'EasyPic으로 보기' 텍스트 메뉴는 완전 삭제하여 오직 사진 카드만 뜨도록 함
            DeleteRegKeyRecursive(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\" + item.ext + L"\\shell\\EasyPic");
            DeleteRegKeyRecursive(HKEY_CURRENT_USER, L"Software\\Classes\\" + item.ext + L"\\shell\\EasyPic");
        }
        DeleteRegKeyRecursive(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\image\\shell\\EasyPic");
    } else {
        // DLL이 없을 때 fallback: Windows 표준 텍스트 메뉴 등록
        std::wstring openCmd = L"\"" + exePath + L"\" \"%1\"";
        std::wstring menuText = L"EasyPic으로 보기";

        SetRegValueString(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\image\\shell\\EasyPic", L"", menuText);
        SetRegValueString(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\image\\shell\\EasyPic", L"Icon", exePath);
        SetRegValueString(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\image\\shell\\EasyPic\\command", L"", openCmd);

        auto allExts = GetSupportedExtensions();
        for (const auto& item : allExts) {
            std::wstring sfaKey = L"Software\\Classes\\SystemFileAssociations\\" + item.ext + L"\\shell\\EasyPic";
            SetRegValueString(HKEY_CURRENT_USER, sfaKey, L"", menuText);
            SetRegValueString(HKEY_CURRENT_USER, sfaKey, L"Icon", exePath);
            SetRegValueString(HKEY_CURRENT_USER, sfaKey + L"\\command", L"", openCmd);

            std::wstring extKey = L"Software\\Classes\\" + item.ext + L"\\shell\\EasyPic";
            SetRegValueString(HKEY_CURRENT_USER, extKey, L"", menuText);
            SetRegValueString(HKEY_CURRENT_USER, extKey, L"Icon", exePath);
            SetRegValueString(HKEY_CURRENT_USER, extKey + L"\\command", L"", openCmd);
        }
    }

    if (notify) {
        NotifyShellRefresh();
    }
    return true;
}

bool FileAssociation::UnregisterShellContextMenu(bool notify) {
    const wchar_t* clsidStr = L"{C6362C0B-9764-4CE1-B34D-EA5970696301}";

    // Approved 키 값 삭제
    HKEY hAppKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Shell Extensions\\Approved", 0, KEY_SET_VALUE, &hAppKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hAppKey, clsidStr);
        RegCloseKey(hAppKey);
    }

    HKEY hBlockedKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Shell Extensions\\Blocked", 0, KEY_SET_VALUE, &hBlockedKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hBlockedKey, L"{FFE2A43C-56B9-4bf5-9A79-CC6D4285608A}");
        RegCloseKey(hBlockedKey);
    }

    std::wstring clsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + clsidStr;
    DeleteRegKeyRecursive(HKEY_CURRENT_USER, clsidKey);

    DeleteRegKeyRecursive(HKEY_CURRENT_USER, L"Software\\Classes\\*\\ShellEx\\ContextMenuHandlers\\EasyPic");
    DeleteRegKeyRecursive(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\image\\ShellEx\\ContextMenuHandlers\\EasyPic");
    DeleteRegKeyRecursive(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\image\\shell\\EasyPic");

    auto allExts = GetSupportedExtensions();
    for (const auto& item : allExts) {
        DeleteRegKeyRecursive(HKEY_CURRENT_USER, L"Software\\Classes\\SystemFileAssociations\\" + item.ext + L"\\ShellEx\\ContextMenuHandlers\\EasyPic");
        DeleteRegKeyRecursive(HKEY_CURRENT_USER, L"Software\\Classes\\" + item.ext + L"\\ShellEx\\ContextMenuHandlers\\EasyPic");

        std::wstring sfaKey = L"Software\\Classes\\SystemFileAssociations\\" + item.ext + L"\\shell\\EasyPic";
        DeleteRegKeyRecursive(HKEY_CURRENT_USER, sfaKey);

        std::wstring extKey = L"Software\\Classes\\" + item.ext + L"\\shell\\EasyPic";
        DeleteRegKeyRecursive(HKEY_CURRENT_USER, extKey);
    }

    if (notify) {
        NotifyShellRefresh();
    }
    return true;
}

bool FileAssociation::RegisterCapabilities() {
    std::wstring exePath = GetExecutablePath();
    std::wstring exeDir = GetExecutableDir();
    std::wstring openCmd = L"\"" + exePath + L"\" \"%1\"";
    std::wstring iconCmd = L"\"" + exePath + L"\",0";

    // 1. ProgID EasyPic.Image
    SetRegValueString(HKEY_CURRENT_USER, L"Software\\Classes\\EasyPic.Image", L"", L"EasyPic 이미지");
    SetRegValueString(HKEY_CURRENT_USER, L"Software\\Classes\\EasyPic.Image\\DefaultIcon", L"", iconCmd);
    SetRegValueString(HKEY_CURRENT_USER, L"Software\\Classes\\EasyPic.Image\\shell\\open\\command", L"", openCmd);

    // 2. Applications\\EasyPic.exe
    SetRegValueString(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\EasyPic.exe", L"FriendlyAppName", L"EasyPic 이미지 뷰어");
    SetRegValueString(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\EasyPic.exe\\DefaultIcon", L"", iconCmd);
    SetRegValueString(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\EasyPic.exe\\shell\\open\\command", L"", openCmd);

    // SupportedTypes & Capabilities
    auto allExts = GetSupportedExtensions();
    SetRegValueString(HKEY_CURRENT_USER, L"Software\\EasyPic\\Capabilities", L"ApplicationDescription", L"초고속 네이티브 이미지 뷰어 EasyPic");
    SetRegValueString(HKEY_CURRENT_USER, L"Software\\EasyPic\\Capabilities", L"ApplicationName", L"EasyPic");

    for (const auto& item : allExts) {
        SetRegValueString(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\EasyPic.exe\\SupportedTypes", item.ext, L"");
        SetRegValueString(HKEY_CURRENT_USER, L"Software\\EasyPic\\Capabilities\\FileAssociations", item.ext, L"EasyPic.Image");
    }

    // RegisteredApplications
    SetRegValueString(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", L"EasyPic", L"Software\\EasyPic\\Capabilities");

    // 4. App Paths
    SetRegValueString(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\EasyPic.exe", L"", exePath);
    SetRegValueString(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\EasyPic.exe", L"Path", exeDir);

    return true;
}

bool FileAssociation::IsExtensionRegistered(const std::wstring& ext) {
    HKEY hKey = nullptr;
    std::wstring subKey = L"Software\\Classes\\" + ext + L"\\OpenWithProgids";
    if (RegOpenKeyExW(HKEY_CURRENT_USER, subKey.c_str(), 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD type = 0;
        LSTATUS status = RegQueryValueExW(hKey, L"EasyPic.Image", nullptr, &type, nullptr, nullptr);
        RegCloseKey(hKey);
        if (status == ERROR_SUCCESS) return true;
    }

    // 또는 Capabilities에 등록되어 있는지
    subKey = L"Software\\EasyPic\\Capabilities\\FileAssociations";
    if (RegOpenKeyExW(HKEY_CURRENT_USER, subKey.c_str(), 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        wchar_t buf[256] = { 0 };
        DWORD cb = sizeof(buf);
        LSTATUS status = RegQueryValueExW(hKey, ext.c_str(), nullptr, nullptr, (LPBYTE)buf, &cb);
        RegCloseKey(hKey);
        if (status == ERROR_SUCCESS && _wcsicmp(buf, L"EasyPic.Image") == 0) {
            return true;
        }
    }

    return false;
}

bool FileAssociation::RegisterExtension(const std::wstring& ext) {
    // 1. HKCU\Software\Classes\<ext>\OpenWithProgids
    std::wstring openWithKey = L"Software\\Classes\\" + ext + L"\\OpenWithProgids";
    SetRegValueString(HKEY_CURRENT_USER, openWithKey, L"EasyPic.Image", L"");

    // 2. HKCU\Software\Classes\<ext>\OpenWithList
    std::wstring openListKey = L"Software\\Classes\\" + ext + L"\\OpenWithList\\EasyPic.exe";
    SetRegValueString(HKEY_CURRENT_USER, openListKey, L"", L"");

    // 3. Capabilities\FileAssociations
    SetRegValueString(HKEY_CURRENT_USER, L"Software\\EasyPic\\Capabilities\\FileAssociations", ext, L"EasyPic.Image");

    return true;
}

bool FileAssociation::UnregisterExtension(const std::wstring& ext) {
    // OpenWithProgids에서 EasyPic.Image 값 삭제
    HKEY hKey = nullptr;
    std::wstring subKey = L"Software\\Classes\\" + ext + L"\\OpenWithProgids";
    if (RegOpenKeyExW(HKEY_CURRENT_USER, subKey.c_str(), 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hKey, L"EasyPic.Image");
        RegCloseKey(hKey);
    }

    // Capabilities\FileAssociations에서 값 삭제
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\EasyPic\\Capabilities\\FileAssociations", 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hKey, ext.c_str());
        RegCloseKey(hKey);
    }

    return true;
}

bool FileAssociation::RegisterAll() {
    RegisterCapabilities();
    auto allExts = GetSupportedExtensions();
    for (const auto& item : allExts) {
        RegisterExtension(item.ext);
    }
    RegisterShellContextMenu(false); // 내부 중복 갱신 억제

    // 설치 시 기본값으로 우클릭 메뉴 등록 상태를 Settings에 반영
    HKEY hSettingsKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\EasyPic\\Settings", 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hSettingsKey, nullptr) == ERROR_SUCCESS) {
        DWORD dwVal = 1;
        RegSetValueExW(hSettingsKey, L"RegisterShellContextMenu", 0, REG_DWORD, (const BYTE*)&dwVal, sizeof(DWORD));
        RegCloseKey(hSettingsKey);
    }

    NotifyShellRefresh();            // 전체 등록 완료 후 단 1회만 최종 갱신
    return true;
}

bool FileAssociation::UnregisterAll() {
    auto allExts = GetSupportedExtensions();
    for (const auto& item : allExts) {
        UnregisterExtension(item.ext);
    }
    UnregisterShellContextMenu(false); // 내부 중복 갱신 억제

    // RegisteredApplications에서 제거
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hKey, L"EasyPic");
        RegCloseKey(hKey);
    }
    NotifyShellRefresh();              // 전체 해제 완료 후 단 1회만 최종 갱신
    return true;
}

void FileAssociation::OpenWindowsDefaultAppsSettings() {
    RegisterCapabilities();
    // Windows 11 공식 딥링크
    HINSTANCE hInst = ShellExecuteW(nullptr, L"open", L"ms-settings:defaultapps?registeredAppUser=EasyPic", nullptr, nullptr, SW_SHOWNORMAL);
    if ((INT_PTR)hInst <= 32) {
        ShellExecuteW(nullptr, L"open", L"ms-settings:defaultapps", nullptr, nullptr, SW_SHOWNORMAL);
    }
}
