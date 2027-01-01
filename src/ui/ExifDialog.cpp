#include "ExifDialog.h"
#include "Theme.h"

HWND ExifDialog::s_hDlg = nullptr;
HWND ExifDialog::s_hWndParent = nullptr;
std::wstring ExifDialog::s_currentPath;
ExifData ExifDialog::s_exifData;

void ExifDialog::Show(HWND hWndParent, const std::wstring& filePath) {
    s_hWndParent = hWndParent;
    s_currentPath = filePath;

    if (s_hDlg && IsWindow(s_hDlg)) {
        UpdatePath(filePath);
        ShowWindow(s_hDlg, SW_SHOW);
        SetForegroundWindow(s_hDlg);
        return;
    }

    s_hDlg = CreateDialogParamW(
        GetModuleHandleW(nullptr),
        MAKEINTRESOURCEW(IDD_EXIF_DIALOG),
        hWndParent,
        DialogProc,
        0
    );

    if (s_hDlg) {
        ShowWindow(s_hDlg, SW_SHOW);
        SetForegroundWindow(s_hDlg);
    }
}

void ExifDialog::UpdatePath(const std::wstring& filePath) {
    s_currentPath = filePath;
    if (s_hDlg && IsWindow(s_hDlg)) {
        LoadData(s_hDlg);
    }
}

bool ExifDialog::IsOpen() {
    return (s_hDlg != nullptr && IsWindow(s_hDlg));
}

void ExifDialog::Close() {
    if (s_hDlg && IsWindow(s_hDlg)) {
        DestroyWindow(s_hDlg);
        s_hDlg = nullptr;
    }
}

INT_PTR CALLBACK ExifDialog::DialogProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_INITDIALOG: {
        s_hDlg = hDlg;
        EasyPicTheme::StyleDialog(hDlg);
        InitListView(hDlg);
        LoadData(hDlg);
        EasyPicTheme::StyleTree(hDlg);
        return TRUE;
    }
    case WM_COMMAND: {
        WORD id = LOWORD(wParam);
        if (id == IDC_BTN_CLOSE_EXIF || id == IDCANCEL) {
            DestroyWindow(hDlg);
            s_hDlg = nullptr;
            return TRUE;
        } else if (id == IDC_BTN_SAVE_EXIF) {
            SaveData(hDlg);
            return TRUE;
        } else if (id == IDC_BTN_RESET_EXIF) {
            LoadData(hDlg);
            return TRUE;
        } else if (id == IDC_BTN_EXIF_PREV) {
            if (s_hWndParent && IsWindow(s_hWndParent)) {
                SendMessageW(s_hWndParent, WM_COMMAND, MAKEWPARAM(IDM_PREV_IMAGE, 0), 0);
            }
            return TRUE;
        } else if (id == IDC_BTN_EXIF_NEXT) {
            if (s_hWndParent && IsWindow(s_hWndParent)) {
                SendMessageW(s_hWndParent, WM_COMMAND, MAKEWPARAM(IDM_NEXT_IMAGE, 0), 0);
            }
            return TRUE;
        }
        break;
    }
    case WM_DESTROY: {
        s_hDlg = nullptr;
        break;
    }
    }
    return FALSE;
}

void ExifDialog::InitListView(HWND hDlg) {
    HWND hList = GetDlgItem(hDlg, IDC_EXIF_LIST);
    if (!hList) return;

    ListView_SetExtendedListViewStyle(hList, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);

    UINT dpi = GetDpiForWindow(hDlg);

    LVCOLUMNW lvc = { 0 };
    lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;

    lvc.iSubItem = 0;
    lvc.pszText = (LPWSTR)L"분류";
    lvc.cx = MulDiv(80, dpi, 96);
    ListView_InsertColumn(hList, 0, &lvc);

    lvc.iSubItem = 1;
    lvc.pszText = (LPWSTR)L"항목";
    lvc.cx = MulDiv(120, dpi, 96);
    ListView_InsertColumn(hList, 1, &lvc);

    lvc.iSubItem = 2;
    lvc.pszText = (LPWSTR)L"값";
    lvc.cx = MulDiv(250, dpi, 96);
    ListView_InsertColumn(hList, 2, &lvc);
}

void ExifDialog::LoadData(HWND hDlg) {
    HWND hList = GetDlgItem(hDlg, IDC_EXIF_LIST);
    ListView_DeleteAllItems(hList);

    if (s_currentPath.empty()) {
        SetWindowTextW(hDlg, L"EXIF 메타데이터 확인 및 수정 - (이미지 없음)");
        return;
    }

    LPCWSTR fName = PathFindFileNameW(s_currentPath.c_str());
    wchar_t titleBuf[512];
    swprintf_s(titleBuf, L"EXIF 메타데이터 - %s", fName);
    SetWindowTextW(hDlg, titleBuf);

    ExifManager::Instance().LoadExif(s_currentPath, s_exifData);

    // 에디트 컨트롤에 현재 값 바인딩
    SetDlgItemTextW(hDlg, IDC_EDT_DATETIME, s_exifData.dateTimeOriginal.c_str());
    SetDlgItemTextW(hDlg, IDC_EDT_CAMERA, s_exifData.cameraModel.c_str());
    SetDlgItemTextW(hDlg, IDC_EDT_DESC, s_exifData.imageDescription.c_str());
    SetDlgItemTextW(hDlg, IDC_EDT_ARTIST, s_exifData.artist.c_str());

    // 리스트뷰에 아이템 추가
    int index = 0;
    for (const auto& item : s_exifData.allItems) {
        LVITEMW lvi = { 0 };
        lvi.mask = LVIF_TEXT;
        lvi.iItem = index;
        lvi.iSubItem = 0;
        lvi.pszText = (LPWSTR)item.category.c_str();
        ListView_InsertItem(hList, &lvi);

        ListView_SetItemText(hList, index, 1, (LPWSTR)item.name.c_str());
        ListView_SetItemText(hList, index, 2, (LPWSTR)item.value.c_str());
        index++;
    }

    if (s_exifData.allItems.empty()) {
        LVITEMW lvi = { 0 };
        lvi.mask = LVIF_TEXT;
        lvi.iItem = 0;
        lvi.pszText = (LPWSTR)L"알림";
        ListView_InsertItem(hList, &lvi);
        ListView_SetItemText(hList, 0, 1, (LPWSTR)L"상태");
        ListView_SetItemText(hList, 0, 2, (LPWSTR)L"이 이미지에는 기록된 EXIF 메타데이터가 없습니다.");
    }
}

void ExifDialog::SaveData(HWND hDlg) {
    wchar_t bufDate[128] = { 0 };
    wchar_t bufCamera[128] = { 0 };
    wchar_t bufDesc[256] = { 0 };
    wchar_t bufArtist[128] = { 0 };

    GetDlgItemTextW(hDlg, IDC_EDT_DATETIME, bufDate, _countof(bufDate));
    GetDlgItemTextW(hDlg, IDC_EDT_CAMERA, bufCamera, _countof(bufCamera));
    GetDlgItemTextW(hDlg, IDC_EDT_DESC, bufDesc, _countof(bufDesc));
    GetDlgItemTextW(hDlg, IDC_EDT_ARTIST, bufArtist, _countof(bufArtist));

    s_exifData.dateTimeOriginal = bufDate;
    s_exifData.cameraModel = bufCamera;
    s_exifData.imageDescription = bufDesc;
    s_exifData.artist = bufArtist;

    std::wstring err;
    if (ExifManager::Instance().SaveExif(s_currentPath, s_exifData, err)) {
        MessageBoxW(hDlg, L"EXIF 메타데이터가 성공적으로 저장되었습니다.", L"저장 완료", MB_OK | MB_ICONINFORMATION);
        LoadData(hDlg);
        if (s_hWndParent && IsWindow(s_hWndParent)) {
            // 부모 창 새로고침
            PostMessageW(s_hWndParent, WM_COMMAND, MAKEWPARAM(IDM_FILE_OPEN, 0), 0);
        }
    } else {
        std::wstring msg = L"메타데이터 저장 실패:\n" + err;
        MessageBoxW(hDlg, msg.c_str(), L"저장 오류", MB_OK | MB_ICONWARNING);
    }
}
