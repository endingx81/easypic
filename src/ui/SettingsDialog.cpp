#include "SettingsDialog.h"
#include "FileAssociation.h"

AppConfig* SettingsDialog::s_pConfig = nullptr;

INT_PTR SettingsDialog::Show(HWND hWndParent, AppConfig& config) {
    s_pConfig = &config;
    return DialogBoxW(
        GetModuleHandleW(nullptr),
        MAKEINTRESOURCEW(IDD_SETTINGS_DIALOG),
        hWndParent,
        DialogProc
    );
}

INT_PTR CALLBACK SettingsDialog::DialogProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_INITDIALOG: {
        EnableThemeDialogTexture(hDlg, ETDT_ENABLETAB);
        InitControls(hDlg);
        return TRUE;
    }
    case WM_COMMAND: {
        WORD id = LOWORD(wParam);
        if (id == IDC_BTN_SETTINGS_CANCEL || id == IDCANCEL) {
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
        } else if (id == IDC_BTN_SETTINGS_OK || id == IDOK) {
            ApplyExtensions(hDlg);
            SaveOptions(hDlg);
            EndDialog(hDlg, IDOK);
            return TRUE;
        } else if (id == IDC_BTN_SELECT_ALL) {
            HWND hList = GetDlgItem(hDlg, IDC_LST_EXTENSIONS);
            int count = ListView_GetItemCount(hList);
            for (int i = 0; i < count; ++i) {
                ListView_SetCheckState(hList, i, TRUE);
            }
            return TRUE;
        } else if (id == IDC_BTN_DESELECT_ALL) {
            HWND hList = GetDlgItem(hDlg, IDC_LST_EXTENSIONS);
            int count = ListView_GetItemCount(hList);
            for (int i = 0; i < count; ++i) {
                ListView_SetCheckState(hList, i, FALSE);
            }
            return TRUE;
        } else if (id == IDC_BTN_APPLY_ASSOC) {
            ApplyExtensions(hDlg);
            MessageBoxW(hDlg, L"선택한 확장자 연결 설정이 시스템에 성공적으로 적용되었습니다.", L"연결 완료 - EasyPic", MB_OK | MB_ICONINFORMATION);
            return TRUE;
        } else if (id == IDC_BTN_WIN11_SETTINGS) {
            FileAssociation::OpenWindowsDefaultAppsSettings();
            return TRUE;
        } else if (id == IDC_BTN_REFRESH_SHELL) {
            FileAssociation::RestartExplorer();
            MessageBoxW(hDlg, L"탐색기가 성공적으로 새로고침되었습니다.\n이제 이미지 파일 우클릭 시 대형 사진 미리보기 카드가 즉시 나타납니다.", L"탐색기 새로고침 완료 - EasyPic", MB_OK | MB_ICONINFORMATION);
            return TRUE;
        }
        break;
    }
    }
    return FALSE;
}

void SettingsDialog::InitControls(HWND hDlg) {
    // 1. 지원 확장자 리스트뷰 초기화
    HWND hList = GetDlgItem(hDlg, IDC_LST_EXTENSIONS);
    if (hList) {
        ListView_SetExtendedListViewStyle(hList, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);

        UINT dpi = GetDpiForWindow(hDlg);
        int col0Width = MulDiv(90, dpi, 96);
        int col1Width = MulDiv(230, dpi, 96);
        int col2Width = MulDiv(90, dpi, 96);

        LVCOLUMNW lvc = { sizeof(LVCOLUMNW) };
        lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;

        lvc.iSubItem = 0;
        lvc.cx = col0Width;
        lvc.pszText = (LPWSTR)L"확장자";
        ListView_InsertColumn(hList, 0, &lvc);

        lvc.iSubItem = 1;
        lvc.cx = col1Width;
        lvc.pszText = (LPWSTR)L"파일 형식 설명";
        ListView_InsertColumn(hList, 1, &lvc);

        lvc.iSubItem = 2;
        lvc.cx = col2Width;
        lvc.pszText = (LPWSTR)L"연결 상태";
        ListView_InsertColumn(hList, 2, &lvc);

        auto exts = FileAssociation::GetSupportedExtensions();
        for (int i = 0; i < (int)exts.size(); ++i) {
            LVITEMW lvi = { sizeof(LVITEMW) };
            lvi.mask = LVIF_TEXT;
            lvi.iItem = i;
            lvi.iSubItem = 0;
            lvi.pszText = (LPWSTR)exts[i].ext.c_str();
            ListView_InsertItem(hList, &lvi);

            ListView_SetItemText(hList, i, 1, (LPWSTR)exts[i].description.c_str());
            ListView_SetItemText(hList, i, 2, (LPWSTR)(exts[i].registered ? L"연결됨" : L"미연결"));

            ListView_SetCheckState(hList, i, exts[i].registered ? TRUE : FALSE);
        }
    }

    if (!s_pConfig) return;

    // 2. 마우스 휠 콤보박스
    HWND hCmbWheel = GetDlgItem(hDlg, IDC_CMB_WHEEL_ACTION);
    if (hCmbWheel) {
        SendMessageW(hCmbWheel, CB_ADDSTRING, 0, (LPARAM)L"이전 / 다음 이미지 넘기기 (기본)");
        SendMessageW(hCmbWheel, CB_ADDSTRING, 0, (LPARAM)L"확대 / 축소 (줌 인/아웃)");
        SendMessageW(hCmbWheel, CB_SETCURSEL, (int)s_pConfig->wheelAction, 0);
    }

    // 3. 기본 이미지 크기 콤보박스
    HWND hCmbView = GetDlgItem(hDlg, IDC_CMB_DEFAULT_VIEW);
    if (hCmbView) {
        SendMessageW(hCmbView, CB_ADDSTRING, 0, (LPARAM)L"화면 스마트 맞춤 (큰 이미지는 축소, 작은 이미지는 100% 원본 - 기본)");
        SendMessageW(hCmbView, CB_ADDSTRING, 0, (LPARAM)L"화면 크기에 맞추기 (모든 이미지 확대/축소)");
        SendMessageW(hCmbView, CB_ADDSTRING, 0, (LPARAM)L"원본 크기 100% (Actual Size)");
        SendMessageW(hCmbView, CB_ADDSTRING, 0, (LPARAM)L"창 너비 맞춤 (Fit Width)");
        SendMessageW(hCmbView, CB_ADDSTRING, 0, (LPARAM)L"창 높이 맞춤 (Fit Height)");
        SendMessageW(hCmbView, CB_SETCURSEL, (int)s_pConfig->defaultViewMode, 0);
    }

    // 4. 배경 테마 콤보박스
    HWND hCmbBg = GetDlgItem(hDlg, IDC_CMB_BG_COLOR);
    if (hCmbBg) {
        SendMessageW(hCmbBg, CB_ADDSTRING, 0, (LPARAM)L"다크 그레이 (어두운 기본 테마)");
        SendMessageW(hCmbBg, CB_ADDSTRING, 0, (LPARAM)L"딥 블랙 (완전 검정색)");
        SendMessageW(hCmbBg, CB_ADDSTRING, 0, (LPARAM)L"라이트 그레이 (밝은 테마)");
        SendMessageW(hCmbBg, CB_SETCURSEL, (int)s_pConfig->bgTheme, 0);
    }

    // 5. 옵션 체크박스들
    CheckDlgButton(hDlg, IDC_CHK_AUTO_ROTATE, s_pConfig->autoRotateExif ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hDlg, IDC_CHK_SHOW_OVERLAY, s_pConfig->showOverlayInfo ? BST_CHECKED : BST_UNCHECKED);
}

void SettingsDialog::ApplyExtensions(HWND hDlg) {
    HWND hList = GetDlgItem(hDlg, IDC_LST_EXTENSIONS);
    if (!hList) return;

    int count = ListView_GetItemCount(hList);
    for (int i = 0; i < count; ++i) {
        wchar_t extBuf[32] = { 0 };
        ListView_GetItemText(hList, i, 0, extBuf, 32);
        if (extBuf[0] == L'\0') continue;

        BOOL isChecked = ListView_GetCheckState(hList, i);
        if (isChecked) {
            FileAssociation::RegisterExtension(extBuf);
            ListView_SetItemText(hList, i, 2, (LPWSTR)L"연결됨");
        } else {
            FileAssociation::UnregisterExtension(extBuf);
            ListView_SetItemText(hList, i, 2, (LPWSTR)L"미연결");
        }
    }

    FileAssociation::RegisterShellContextMenu();
}

void SettingsDialog::SaveOptions(HWND hDlg) {
    if (!s_pConfig) return;

    HWND hCmbWheel = GetDlgItem(hDlg, IDC_CMB_WHEEL_ACTION);
    if (hCmbWheel) {
        s_pConfig->wheelAction = (WheelAction)SendMessageW(hCmbWheel, CB_GETCURSEL, 0, 0);
    }

    HWND hCmbView = GetDlgItem(hDlg, IDC_CMB_DEFAULT_VIEW);
    if (hCmbView) {
        s_pConfig->defaultViewMode = (ViewMode)SendMessageW(hCmbView, CB_GETCURSEL, 0, 0);
    }

    HWND hCmbBg = GetDlgItem(hDlg, IDC_CMB_BG_COLOR);
    if (hCmbBg) {
        s_pConfig->bgTheme = (BgTheme)SendMessageW(hCmbBg, CB_GETCURSEL, 0, 0);
    }

    s_pConfig->autoRotateExif = (IsDlgButtonChecked(hDlg, IDC_CHK_AUTO_ROTATE) == BST_CHECKED);
    s_pConfig->showOverlayInfo = (IsDlgButtonChecked(hDlg, IDC_CHK_SHOW_OVERLAY) == BST_CHECKED);

    SaveConfigToRegistry(*s_pConfig);
}

void SettingsDialog::LoadConfigFromRegistry(AppConfig& config) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\EasyPic\\Settings", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD dwVal = 0, dwSize = sizeof(DWORD);
        if (RegQueryValueExW(hKey, L"WheelAction", nullptr, nullptr, (LPBYTE)&dwVal, &dwSize) == ERROR_SUCCESS) {
            config.wheelAction = (WheelAction)dwVal;
        }
        dwSize = sizeof(DWORD);
        if (RegQueryValueExW(hKey, L"DefaultViewMode", nullptr, nullptr, (LPBYTE)&dwVal, &dwSize) == ERROR_SUCCESS) {
            config.defaultViewMode = (ViewMode)dwVal;
        }
        dwSize = sizeof(DWORD);
        if (RegQueryValueExW(hKey, L"BgTheme", nullptr, nullptr, (LPBYTE)&dwVal, &dwSize) == ERROR_SUCCESS) {
            config.bgTheme = (BgTheme)dwVal;
        }
        dwSize = sizeof(DWORD);
        if (RegQueryValueExW(hKey, L"AutoRotateExif", nullptr, nullptr, (LPBYTE)&dwVal, &dwSize) == ERROR_SUCCESS) {
            config.autoRotateExif = (dwVal != 0);
        }
        dwSize = sizeof(DWORD);
        if (RegQueryValueExW(hKey, L"ShowOverlayInfo", nullptr, nullptr, (LPBYTE)&dwVal, &dwSize) == ERROR_SUCCESS) {
            config.showOverlayInfo = (dwVal != 0);
        }
        RegCloseKey(hKey);
    }
}

void SettingsDialog::SaveConfigToRegistry(const AppConfig& config) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\EasyPic\\Settings", 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        DWORD dwVal = (DWORD)config.wheelAction;
        RegSetValueExW(hKey, L"WheelAction", 0, REG_DWORD, (const BYTE*)&dwVal, sizeof(DWORD));
        dwVal = (DWORD)config.defaultViewMode;
        RegSetValueExW(hKey, L"DefaultViewMode", 0, REG_DWORD, (const BYTE*)&dwVal, sizeof(DWORD));
        dwVal = (DWORD)config.bgTheme;
        RegSetValueExW(hKey, L"BgTheme", 0, REG_DWORD, (const BYTE*)&dwVal, sizeof(DWORD));
        dwVal = config.autoRotateExif ? 1 : 0;
        RegSetValueExW(hKey, L"AutoRotateExif", 0, REG_DWORD, (const BYTE*)&dwVal, sizeof(DWORD));
        dwVal = config.showOverlayInfo ? 1 : 0;
        RegSetValueExW(hKey, L"ShowOverlayInfo", 0, REG_DWORD, (const BYTE*)&dwVal, sizeof(DWORD));
        RegCloseKey(hKey);
    }
}
