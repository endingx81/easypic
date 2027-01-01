#include "ImageBatchDialog.h"
#include "MainWindow.h"
#include "ImageEngine.h"
#include "CustomImageDecoders.h"
#include "FileList.h"
#include "Theme.h"
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <filesystem>

#pragma comment(lib, "comctl32.lib")

static HBRUSH GetBatchCheckerBrush() {
    static HBRUSH s_hBrush = nullptr;
    if (!s_hBrush) {
        const int cellSize = 8;
        const int bmpSize = cellSize * 2;
        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = bmpSize;
        bmi.bmiHeader.biHeight = bmpSize;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        uint32_t pixels[16 * 16];
        uint32_t c1 = 0xFFFFFFFF;
        uint32_t c2 = 0xFFE4E4E4;

        for (int y = 0; y < bmpSize; ++y) {
            for (int x = 0; x < bmpSize; ++x) {
                int cellX = x / cellSize;
                int cellY = y / cellSize;
                pixels[y * bmpSize + x] = ((cellX + cellY) % 2 == 0) ? c1 : c2;
            }
        }

        HDC hdcScreen = GetDC(nullptr);
        HBITMAP hBmp = CreateDIBitmap(hdcScreen, &bmi.bmiHeader, CBM_INIT, pixels, &bmi, DIB_RGB_COLORS);
        ReleaseDC(nullptr, hdcScreen);

        if (hBmp) {
            s_hBrush = CreatePatternBrush(hBmp);
            DeleteObject(hBmp);
        }
    }
    return s_hBrush;
}

static std::wstring FormatFileSize(ULONGLONG size) {
    wchar_t buf[64];
    if (size >= 1024 * 1024 * 1024) {
        swprintf_s(buf, L"%.2f GB", (double)size / (1024.0 * 1024.0 * 1024.0));
    } else if (size >= 1024 * 1024) {
        swprintf_s(buf, L"%.2f MB", (double)size / (1024.0 * 1024.0));
    } else if (size >= 1024) {
        swprintf_s(buf, L"%.1f KB", (double)size / 1024.0);
    } else {
        swprintf_s(buf, L"%llu B", size);
    }
    return buf;
}

// 미리보기(UpdatePreview)와 실제 파일 변환(ProcessSingleItem)이 100% 동일하게 공유하는 단일 통합 변환 엔진
static HBITMAP RenderTransformedBitmap(
    HBITMAP hSrc,
    UINT srcW,
    UINT srcH,
    UINT targetW,
    UINT targetH,
    int rotation,       // 0, 90, 180, 270
    bool flipH,
    bool flipV,
    bool hasAlpha,
    bool isCheckerBg = false,
    bool isOpaqueJpeg = false
) {
    if (!hSrc || srcW == 0 || srcH == 0 || targetW == 0 || targetH == 0) return nullptr;

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = (LONG)targetW;
    bmi.bmiHeader.biHeight = -(LONG)targetH; // Top-down DIB
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* pBits = nullptr;
    HDC hdcScreen = GetDC(nullptr);
    HBITMAP hDst = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, &pBits, nullptr, 0);
    if (!hDst || !pBits) {
        if (hdcScreen) ReleaseDC(nullptr, hdcScreen);
        return nullptr;
    }

    HDC hdcDst = CreateCompatibleDC(hdcScreen);
    HDC hdcSrc = CreateCompatibleDC(hdcScreen);
    HGDIOBJ oldDstBm = SelectObject(hdcDst, hDst);
    HGDIOBJ oldSrcBm = SelectObject(hdcSrc, hSrc);

    // 1. 배경 처리
    RECT rc = { 0, 0, (int)targetW, (int)targetH };
    if (isCheckerBg) {
        FillRect(hdcDst, &rc, GetBatchCheckerBrush());
    } else if (isOpaqueJpeg) {
        FillRect(hdcDst, &rc, (HBRUSH)GetStockObject(WHITE_BRUSH));
    }

    // 2. 고품질 하프톤 블렌딩 설정
    SetStretchBltMode(hdcDst, HALFTONE);
    SetBrushOrgEx(hdcDst, 0, 0, nullptr);

    // 3. 기하학적 변환 렌더링 (화면 미리보기와 100% 동일한 GDI 좌표계)
    if (rotation == 0 && !flipH && !flipV) {
        if (hasAlpha && (isCheckerBg || isOpaqueJpeg)) {
            BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
            GdiAlphaBlend(hdcDst, 0, 0, targetW, targetH, hdcSrc, 0, 0, srcW, srcH, bf);
        } else {
            StretchBlt(hdcDst, 0, 0, targetW, targetH, hdcSrc, 0, 0, srcW, srcH, SRCCOPY);
        }
    } else {
        POINT pts[3];
        int left = 0, top = 0, right = (int)targetW, bottom = (int)targetH;
        if (flipH) std::swap(left, right);
        if (flipV) std::swap(top, bottom);

        switch (rotation) {
        case 0:   pts[0] = { left, top };     pts[1] = { right, top };    pts[2] = { left, bottom };  break;
        case 90:  pts[0] = { right, top };    pts[1] = { right, bottom }; pts[2] = { left, top };     break;
        case 180: pts[0] = { right, bottom }; pts[1] = { left, bottom };  pts[2] = { right, top };    break;
        case 270: pts[0] = { left, bottom };  pts[1] = { left, top };     pts[2] = { right, bottom }; break;
        default:  pts[0] = { left, top };     pts[1] = { right, top };    pts[2] = { left, bottom };  break;
        }
        PlgBlt(hdcDst, pts, hdcSrc, 0, 0, srcW, srcH, nullptr, 0, 0);
    }

    SelectObject(hdcSrc, oldSrcBm);
    DeleteDC(hdcSrc);
    SelectObject(hdcDst, oldDstBm);
    DeleteDC(hdcDst);
    ReleaseDC(nullptr, hdcScreen);

    // 4. 투명 알파 채널 안전 보정 (PNG 저장 시 GDI가 알파를 0으로 덮어쓴 경우 0xFF 복원)
    if (!isCheckerBg && !isOpaqueJpeg) {
        uint32_t* pPix = (uint32_t*)pBits;
        size_t total = (size_t)targetW * targetH;
        bool allZero = true;
        for (size_t i = 0; i < total; ++i) {
            if ((pPix[i] >> 24) != 0) {
                allZero = false;
                break;
            }
        }
        if (allZero) {
            for (size_t i = 0; i < total; ++i) {
                pPix[i] |= 0xFF000000;
            }
        }
    }

    return hDst;
}

// 투명 배경 흰색 알파 합성 (JPEG 등 불투명 포맷 저장 시 검게 타는 현상 완전 방지)
static std::vector<BYTE> ConvertTo24bppWithAlphaBlend(HBITMAP hBmp, UINT width, UINT height, UINT& outStride) {
    outStride = ((width * 3 + 3) / 4) * 4;
    std::vector<BYTE> bgrData((size_t)outStride * height, 0xFF);

    DIBSECTION ds;
    if (GetObjectW(hBmp, sizeof(ds), &ds) == 0 || !ds.dsBm.bmBits) return bgrData;

    const uint32_t* src = (const uint32_t*)ds.dsBm.bmBits;

    for (UINT y = 0; y < height; ++y) {
        BYTE* rowDst = &bgrData[(size_t)y * outStride];
        const uint32_t* rowSrc = &src[(size_t)y * width];
        for (UINT x = 0; x < width; ++x) {
            uint32_t pixel = rowSrc[x];
            uint32_t a = (pixel >> 24) & 0xFF;
            uint32_t r = (pixel >> 16) & 0xFF;
            uint32_t g = (pixel >> 8) & 0xFF;
            uint32_t b = pixel & 0xFF;

            if (a < 255) {
                // 흰색 배경(255, 255, 255)과 알파 블렌딩 합성
                r = (r * a + 255 * (255 - a)) / 255;
                g = (g * a + 255 * (255 - a)) / 255;
                b = (b * a + 255 * (255 - a)) / 255;
            }

            rowDst[x * 3 + 0] = (BYTE)b;
            rowDst[x * 3 + 1] = (BYTE)g;
            rowDst[x * 3 + 2] = (BYTE)r;
        }
    }
    return bgrData;
}

#define WM_BATCH_PROGRESS   (WM_USER + 201)
#define WM_BATCH_ITEM_DONE  (WM_USER + 202)
#define WM_BATCH_ALL_DONE   (WM_USER + 203)

ImageBatchDialog::ImageBatchDialog() {
}

ImageBatchDialog::~ImageBatchDialog() {
    if (m_workerThread.joinable()) {
        m_isConverting = false;
        m_workerThread.join();
    }
    if (m_hPreviewOrigBmp) {
        DeleteObject(m_hPreviewOrigBmp);
        m_hPreviewOrigBmp = nullptr;
    }
    if (m_hPreviewNewBmp) {
        DeleteObject(m_hPreviewNewBmp);
        m_hPreviewNewBmp = nullptr;
    }
    if (m_hFont) DeleteObject(m_hFont);
    if (m_hFontBold) DeleteObject(m_hFontBold);
    if (m_hFontTitle) DeleteObject(m_hFontTitle);
}

void ImageBatchDialog::Show(HWND hWndOwner, const std::wstring& currentPath) {
    ImageBatchDialog* dlg = new ImageBatchDialog();
    if (!dlg->Create(hWndOwner, currentPath)) {
        delete dlg;
    }
}

bool ImageBatchDialog::Create(HWND hWndOwner, const std::wstring& currentPath) {
    m_hWndOwner = hWndOwner;

    HINSTANCE hInstance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wcex = { sizeof(WNDCLASSEXW) };
    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = StaticWndProc;
    wcex.hInstance = hInstance;
    wcex.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wcex.hbrBackground = EasyPicTheme::WhiteBrush();
    wcex.lpszClassName = L"EasyPic_BatchEditor";
    wcex.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
    RegisterClassExW(&wcex);

    m_hWnd = CreateWindowExW(
        WS_EX_ACCEPTFILES,
        L"EasyPic_BatchEditor",
        L"EasyPic - 이미지 수정 및 일괄 변환",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 1200, 800,
        hWndOwner, nullptr, hInstance, this
    );

    if (!m_hWnd) return false;

    // 밝은 색상 타이틀바 적용
    BOOL darkMode = FALSE;
    DwmSetWindowAttribute(m_hWnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &darkMode, sizeof(darkMode));
    COLORREF captionColor = EasyPicTheme::kWhite;
    COLORREF textColor = EasyPicTheme::kText;
    DwmSetWindowAttribute(m_hWnd, 35 /* DWMWA_CAPTION_COLOR */, &captionColor, sizeof(captionColor));
    DwmSetWindowAttribute(m_hWnd, 36 /* DWMWA_TEXT_COLOR */, &textColor, sizeof(textColor));

    InitControls();

    // 초기 목록 추가: 오직 현재 보고 있던 파일 딱 1개만 추가! (사용자 요청 반영)
    if (!currentPath.empty()) {
        AddFilesToList({ currentPath });
    }

    if (!m_items.empty()) {
        ListView_SetItemState(m_hListView, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        m_selectedItemIndex = 0;

        // 원본 크기로 에디트 초기화
        m_isUpdatingAspect = true;
        SetWindowTextW(m_hEdtWidth, std::to_wstring(m_items[0].origW).c_str());
        SetWindowTextW(m_hEdtHeight, std::to_wstring(m_items[0].origH).c_str());
        m_isUpdatingAspect = false;

        UpdatePreview();
    }

    // 요구사항: 최대화 창으로 오픈!
    ShowWindow(m_hWnd, SW_MAXIMIZE);
    UpdateWindow(m_hWnd);

    return true;
}

LRESULT CALLBACK ImageBatchDialog::StaticWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    ImageBatchDialog* pThis = nullptr;
    if (uMsg == WM_NCCREATE) {
        CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        pThis = reinterpret_cast<ImageBatchDialog*>(cs->lpCreateParams);
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pThis));
        pThis->m_hWnd = hWnd;
    } else {
        pThis = reinterpret_cast<ImageBatchDialog*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));
    }

    if (pThis) {
        return pThis->HandleMessage(hWnd, uMsg, wParam, lParam);
    }
    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

void ImageBatchDialog::InitControls() {
    HINSTANCE hInst = GetModuleHandleW(nullptr);

    int dpi = 96;
    HDC hdc = GetDC(m_hWnd);
    if (hdc) {
        dpi = GetDeviceCaps(hdc, LOGPIXELSX);
        ReleaseDC(m_hWnd, hdc);
    }

    m_hFont = CreateFontW(-MulDiv(9, dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"맑은 고딕");
    m_hFontBold = CreateFontW(-MulDiv(9, dpi, 72), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"맑은 고딕");
    m_hFontTitle = CreateFontW(-MulDiv(11, dpi, 72), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"맑은 고딕");

    // 좌측 목록 버튼들
    m_hBtnAddFile = CreateWindowExW(0, L"BUTTON", L"+ 파일 추가...", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_BTN_ADDFILE, hInst, nullptr);
    m_hBtnAddFolder = CreateWindowExW(0, L"BUTTON", L"+ 폴더 추가...", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_BTN_ADDFOLDER, hInst, nullptr);
    m_hBtnDel = CreateWindowExW(0, L"BUTTON", L"선택 삭제", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_BTN_DELFILE, hInst, nullptr);
    m_hBtnClear = CreateWindowExW(0, L"BUTTON", L"전체 비우기", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_BTN_CLEAR, hInst, nullptr);

    // 리스트뷰
    m_hListView = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_LIST, hInst, nullptr);
    ListView_SetExtendedListViewStyle(m_hListView, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);

    LVCOLUMNW lvc = { sizeof(LVCOLUMNW) };
    lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;

    lvc.pszText = (LPWSTR)L"#";
    lvc.cx = MulDiv(40, dpi, 96);
    ListView_InsertColumn(m_hListView, 0, &lvc);

    lvc.pszText = (LPWSTR)L"파일명";
    lvc.cx = MulDiv(220, dpi, 96);
    ListView_InsertColumn(m_hListView, 1, &lvc);

    lvc.pszText = (LPWSTR)L"원본 해상도";
    lvc.cx = MulDiv(110, dpi, 96);
    ListView_InsertColumn(m_hListView, 2, &lvc);

    lvc.pszText = (LPWSTR)L"파일 크기";
    lvc.cx = MulDiv(90, dpi, 96);
    ListView_InsertColumn(m_hListView, 3, &lvc);

    lvc.pszText = (LPWSTR)L"상태";
    lvc.cx = MulDiv(100, dpi, 96);
    ListView_InsertColumn(m_hListView, 4, &lvc);

    // 우측 옵션 컨트롤들
    // 1. 크기 변경
    m_hChkResize = CreateWindowExW(0, L"BUTTON", L"이미지 크기 변경 (Resize)", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_CHK_RESIZE, hInst, nullptr);

    // 1-1. 비율
    m_hRadPct = CreateWindowExW(0, L"BUTTON", L"비율 (Percent):", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | WS_GROUP,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_RAD_RESIZE_PCT, hInst, nullptr);
    m_hEdtPct = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"50", WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_MULTILINE,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_EDT_PCT, hInst, nullptr);

    // 1-2. 직접 해상도 입력 (가로세로 비율 유지 연동)
    m_hRadExact = CreateWindowExW(0, L"BUTTON", L"직접 해상도 입력:", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_RAD_RESIZE_EXACT, hInst, nullptr);
    m_hEdtWidth = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"1920", WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_MULTILINE,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_EDT_WIDTH, hInst, nullptr);
    m_hEdtHeight = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"1080", WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_MULTILINE,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_EDT_HEIGHT, hInst, nullptr);
    m_hChkAspect = CreateWindowExW(0, L"BUTTON", L"가로세로 비율 유지", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_CHK_ASPECT, hInst, nullptr);

    // 1-3. 특정 축 기준 크기 지정 (비율 유지)
    m_hRadAxis = CreateWindowExW(0, L"BUTTON", L"특정 축 기준 맞춤 (비율 유지):", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_RAD_RESIZE_AXIS, hInst, nullptr);
    m_hCmbAxis = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_CMB_AXIS, hInst, nullptr);
    SendMessageW(m_hCmbAxis, CB_ADDSTRING, 0, (LPARAM)L"너비(Width) 기준");
    SendMessageW(m_hCmbAxis, CB_ADDSTRING, 0, (LPARAM)L"높이(Height) 기준");
    SendMessageW(m_hCmbAxis, CB_ADDSTRING, 0, (LPARAM)L"긴 축(Long edge) 기준");
    SendMessageW(m_hCmbAxis, CB_ADDSTRING, 0, (LPARAM)L"짧은 축(Short edge) 기준");
    SendMessageW(m_hCmbAxis, CB_SETCURSEL, 0, 0);

    m_hEdtAxis = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"1920", WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_MULTILINE,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_EDT_AXIS, hInst, nullptr);

    Button_SetCheck(m_hRadExact, BST_CHECKED);
    Button_SetCheck(m_hChkAspect, BST_CHECKED);

    // 2. 회전 및 반전
    m_hCmbRotate = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_CMB_ROTATE, hInst, nullptr);
    SendMessageW(m_hCmbRotate, CB_ADDSTRING, 0, (LPARAM)L"회전 안 함 (0°)");
    SendMessageW(m_hCmbRotate, CB_ADDSTRING, 0, (LPARAM)L"시계방향 90° 회전");
    SendMessageW(m_hCmbRotate, CB_ADDSTRING, 0, (LPARAM)L"180° 회전");
    SendMessageW(m_hCmbRotate, CB_ADDSTRING, 0, (LPARAM)L"반시계방향 90° (270°) 회전");
    SendMessageW(m_hCmbRotate, CB_ADDSTRING, 0, (LPARAM)L"좌우 반전 (수평 뒤집기)");
    SendMessageW(m_hCmbRotate, CB_ADDSTRING, 0, (LPARAM)L"상하 반전 (수직 뒤집기)");
    SendMessageW(m_hCmbRotate, CB_SETCURSEL, 0, 0);

    m_hChkFlipH = CreateWindowExW(0, L"BUTTON", L"좌우 반전 (Horizontal)", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_CHK_FLIPH, hInst, nullptr);
    m_hChkFlipV = CreateWindowExW(0, L"BUTTON", L"상하 반전 (Vertical)", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_CHK_FLIPV, hInst, nullptr);

    // 3. 파일 포맷 및 품질
    m_hCmbFormat = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_CMB_FORMAT, hInst, nullptr);
    SendMessageW(m_hCmbFormat, CB_ADDSTRING, 0, (LPARAM)L"원본 포맷 유지");
    SendMessageW(m_hCmbFormat, CB_ADDSTRING, 0, (LPARAM)L"JPEG (.jpg)");
    SendMessageW(m_hCmbFormat, CB_ADDSTRING, 0, (LPARAM)L"PNG 무손실 (.png)");
    SendMessageW(m_hCmbFormat, CB_ADDSTRING, 0, (LPARAM)L"Windows 비트맵 (.bmp)");
    SendMessageW(m_hCmbFormat, CB_ADDSTRING, 0, (LPARAM)L"TIFF 무손실 (.tif)");
    SendMessageW(m_hCmbFormat, CB_SETCURSEL, 0, 0);

    m_hEdtQuality = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"90", WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_MULTILINE,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_EDT_QUALITY, hInst, nullptr);

    // 4. 저장 위치
    m_hRadDestSame = CreateWindowExW(0, L"BUTTON", L"원본 파일과 동일한 위치에 저장", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | WS_GROUP,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_RAD_DEST_SAME, hInst, nullptr);
    m_hRadDestCustom = CreateWindowExW(0, L"BUTTON", L"지정한 폴더에 저장:", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_RAD_DEST_CUSTOM, hInst, nullptr);
    m_hEdtDestPath = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_MULTILINE,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_EDT_DEST_PATH, hInst, nullptr);
    m_hBtnDestBrowse = CreateWindowExW(0, L"BUTTON", L"찾아보기...", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_BTN_DEST_BROWSE, hInst, nullptr);
    Button_SetCheck(m_hRadDestSame, BST_CHECKED);

    // 5. 파일명 규칙
    m_hRadNameOrig = CreateWindowExW(0, L"BUTTON", L"원본 이름 유지", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | WS_GROUP,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_RAD_NAME_ORIG, hInst, nullptr);
    m_hRadNamePrefix = CreateWindowExW(0, L"BUTTON", L"접두사 (앞에 붙이기):", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_RAD_NAME_PREFIX, hInst, nullptr);
    m_hEdtPrefix = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"edit_", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOHSCROLL,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_EDT_PREFIX, hInst, nullptr);

    m_hRadNameSuffix = CreateWindowExW(0, L"BUTTON", L"접미사 (뒤에 붙이기):", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_RAD_NAME_SUFFIX, hInst, nullptr);
    m_hEdtSuffix = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"_edit", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOHSCROLL,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_EDT_SUFFIX, hInst, nullptr);

    m_hRadNameSeq = CreateWindowExW(0, L"BUTTON", L"일련번호 매기기:", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_RAD_NAME_SEQ, hInst, nullptr);
    m_hEdtSeqBase = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"사진_", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOHSCROLL,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_EDT_SEQ_BASE, hInst, nullptr);

    Button_SetCheck(m_hRadNameSuffix, BST_CHECKED);

    // 하단 바
    m_hProgressBar = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE | PBS_SMOOTH,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_PROGRESS, hInst, nullptr);
    m_hLblStatus = CreateWindowExW(0, L"STATIC", L"준비 완료 (사진을 선택하고 변환 옵션을 설정하세요)", WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_LBL_STATUS, hInst, nullptr);

    m_hBtnConvertSel = CreateWindowExW(0, L"BUTTON", L"선택한 1개만 저장/적용", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_BTN_CONVERT_SEL, hInst, nullptr);
    m_hBtnConvertAll = CreateWindowExW(0, L"BUTTON", L"전체 일괄 변환 시작", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_BTN_CONVERT_ALL, hInst, nullptr);
    m_hBtnClose = CreateWindowExW(0, L"BUTTON", L"닫기", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 0, 0, m_hWnd, (HMENU)IDC_BATCH_BTN_CLOSE, hInst, nullptr);

    EnumChildWindows(m_hWnd, [](HWND hChild, LPARAM lParam) -> BOOL {
        SendMessageW(hChild, WM_SETFONT, (WPARAM)lParam, TRUE);
        return TRUE;
    }, (LPARAM)m_hFont);

    SendMessageW(m_hBtnConvertAll, WM_SETFONT, (WPARAM)m_hFontBold, TRUE);
    // clearMax v1.46 테마 적용 (흰 배경/네모/파란 체크 등)
    EasyPicTheme::StyleTree(m_hWnd);
    UpdateOptionControlsEnableState();
}

void ImageBatchDialog::UpdateLayout(int width, int height) {
    if (width <= 0 || height <= 0) return;

    int dpi = 96;
    HDC hdc = GetDC(m_hWnd);
    if (hdc) {
        dpi = GetDeviceCaps(hdc, LOGPIXELSX);
        ReleaseDC(m_hWnd, hdc);
    }

    int pad = MulDiv(12, dpi, 96);
    int bottomH = MulDiv(60, dpi, 96);
    int mainH = height - bottomH - pad * 2;

    int topH = (mainH * 48) / 100;
    if (topH < MulDiv(340, dpi, 96)) topH = MulDiv(340, dpi, 96);
    if (topH > mainH - MulDiv(220, dpi, 96)) topH = mainH - MulDiv(220, dpi, 96);

    int leftW = (width - pad * 3) / 2;
    int rightW = (width - pad * 3) - leftW;

    int leftX = pad;
    int rightX = leftX + leftW + pad;

    // 1. 좌측 상단 버튼들
    int btnH = MulDiv(26, dpi, 96);
    int btnW = (leftW - pad * 3) / 4;
    MoveWindow(m_hBtnAddFile, leftX, pad, btnW, btnH, TRUE);
    MoveWindow(m_hBtnAddFolder, leftX + btnW + pad, pad, btnW, btnH, TRUE);
    MoveWindow(m_hBtnDel, leftX + (btnW + pad) * 2, pad, btnW, btnH, TRUE);
    MoveWindow(m_hBtnClear, leftX + (btnW + pad) * 3, pad, btnW, btnH, TRUE);

    // 2. 좌측 상단 리스트뷰 (상단 영역 전체 채움)
    int listY = pad + btnH + pad;
    int listH = topH - btnH - pad;
    MoveWindow(m_hListView, leftX, listY, leftW, listH, TRUE);

    // 3. 우측 상단 옵션 패널 배치
    int curY = pad;
    int groupPad = MulDiv(8, dpi, 96);
    int editH = MulDiv(22, dpi, 96);

    // [그룹 1: 크기 변경]
    MoveWindow(m_hChkResize, rightX, curY, rightW, editH, TRUE);
    curY += editH + groupPad;

    // 1-1. 비율
    MoveWindow(m_hRadPct, rightX + pad, curY, MulDiv(110, dpi, 96), editH, TRUE);
    MoveWindow(m_hEdtPct, rightX + pad + MulDiv(115, dpi, 96), curY, MulDiv(60, dpi, 96), editH, TRUE);
    curY += editH + groupPad / 2;

    // 1-2. 직접 해상도
    MoveWindow(m_hRadExact, rightX + pad, curY, MulDiv(130, dpi, 96), editH, TRUE);
    MoveWindow(m_hEdtWidth, rightX + pad + MulDiv(135, dpi, 96), curY, MulDiv(65, dpi, 96), editH, TRUE);
    MoveWindow(m_hEdtHeight, rightX + pad + MulDiv(205, dpi, 96), curY, MulDiv(65, dpi, 96), editH, TRUE);
    MoveWindow(m_hChkAspect, rightX + pad + MulDiv(275, dpi, 96), curY, MulDiv(130, dpi, 96), editH, TRUE);
    curY += editH + groupPad / 2;

    // 1-3. 특정 축 기준
    MoveWindow(m_hRadAxis, rightX + pad, curY, MulDiv(195, dpi, 96), editH, TRUE);
    MoveWindow(m_hCmbAxis, rightX + pad + MulDiv(200, dpi, 96), curY, MulDiv(150, dpi, 96), editH * 6, TRUE);
    MoveWindow(m_hEdtAxis, rightX + pad + MulDiv(355, dpi, 96), curY, MulDiv(65, dpi, 96), editH, TRUE);
    curY += editH + groupPad * 2;

    // [그룹 2: 회전 및 반전]
    MoveWindow(m_hCmbRotate, rightX, curY, MulDiv(220, dpi, 96), editH * 6, TRUE);
    MoveWindow(m_hChkFlipH, rightX + MulDiv(230, dpi, 96), curY, MulDiv(150, dpi, 96), editH, TRUE);
    MoveWindow(m_hChkFlipV, rightX + MulDiv(385, dpi, 96), curY, MulDiv(145, dpi, 96), editH, TRUE);
    curY += editH + groupPad * 2;

    // [그룹 3: 파일 포맷 및 화질]
    MoveWindow(m_hCmbFormat, rightX, curY, MulDiv(220, dpi, 96), editH * 6, TRUE);
    MoveWindow(m_hEdtQuality, rightX + MulDiv(230, dpi, 96), curY, MulDiv(60, dpi, 96), editH, TRUE);
    curY += editH + groupPad * 2;

    // [그룹 4: 저장 위치]
    MoveWindow(m_hRadDestSame, rightX, curY, rightW, editH, TRUE);
    curY += editH + groupPad / 2;
    MoveWindow(m_hRadDestCustom, rightX, curY, MulDiv(130, dpi, 96), editH, TRUE);
    MoveWindow(m_hEdtDestPath, rightX + MulDiv(135, dpi, 96), curY, rightW - MulDiv(230, dpi, 96), editH, TRUE);
    MoveWindow(m_hBtnDestBrowse, rightX + rightW - MulDiv(90, dpi, 96), curY, MulDiv(90, dpi, 96), editH, TRUE);
    curY += editH + groupPad * 2;

    // [그룹 5: 파일명 규칙]
    MoveWindow(m_hRadNameOrig, rightX, curY, MulDiv(120, dpi, 96), editH, TRUE);
    curY += editH + groupPad / 2;
    MoveWindow(m_hRadNamePrefix, rightX, curY, MulDiv(160, dpi, 96), editH, TRUE);
    MoveWindow(m_hEdtPrefix, rightX + MulDiv(165, dpi, 96), curY, MulDiv(120, dpi, 96), editH, TRUE);
    curY += editH + groupPad / 2;
    MoveWindow(m_hRadNameSuffix, rightX, curY, MulDiv(160, dpi, 96), editH, TRUE);
    MoveWindow(m_hEdtSuffix, rightX + MulDiv(165, dpi, 96), curY, MulDiv(120, dpi, 96), editH, TRUE);
    curY += editH + groupPad / 2;
    MoveWindow(m_hRadNameSeq, rightX, curY, MulDiv(160, dpi, 96), editH, TRUE);
    MoveWindow(m_hEdtSeqBase, rightX + MulDiv(165, dpi, 96), curY, MulDiv(120, dpi, 96), editH, TRUE);

    // 4. 하단 미리보기 영역 분할 (좌측하단: 원본 이미지, 우측하단: 변환 예정 이미지)
    int btmPrevY = pad + topH + pad;
    int btmPrevH = mainH - topH - pad;
    m_rcPreviewOrig = { leftX, btmPrevY, leftX + leftW, btmPrevY + btmPrevH };
    m_rcPreviewNew  = { rightX, btmPrevY, rightX + rightW, btmPrevY + btmPrevH };

    // 5. 하단 바 (진행률 및 동작 버튼)
    int btmY = height - bottomH + pad / 2;
    int progressW = width - MulDiv(380, dpi, 96) - pad * 2;
    MoveWindow(m_hProgressBar, pad, btmY, progressW, MulDiv(18, dpi, 96), TRUE);
    MoveWindow(m_hLblStatus, pad, btmY + MulDiv(22, dpi, 96), progressW, MulDiv(18, dpi, 96), TRUE);

    int btnActionY = btmY;
    int btnActionH = MulDiv(36, dpi, 96);
    int rightBtnsX = width - MulDiv(380, dpi, 96) - pad;
    MoveWindow(m_hBtnConvertSel, rightBtnsX, btnActionY, MulDiv(140, dpi, 96), btnActionH, TRUE);
    MoveWindow(m_hBtnConvertAll, rightBtnsX + MulDiv(145, dpi, 96), btnActionY, MulDiv(150, dpi, 96), btnActionH, TRUE);
    MoveWindow(m_hBtnClose, rightBtnsX + MulDiv(300, dpi, 96), btnActionY, MulDiv(70, dpi, 96), btnActionH, TRUE);

    InvalidateRect(m_hWnd, &m_rcPreviewOrig, TRUE);
    InvalidateRect(m_hWnd, &m_rcPreviewNew, TRUE);
}

void ImageBatchDialog::AddFilesToList(const std::vector<std::wstring>& files) {
    for (const auto& path : files) {
        if (!FileList::IsSupportedImageExtension(path) && !CustomImageDecoders::IsCustomFormat(path)) {
            continue;
        }

        bool alreadyExists = false;
        for (const auto& it : m_items) {
            if (_wcsicmp(it.filePath.c_str(), path.c_str()) == 0) {
                alreadyExists = true;
                break;
            }
        }
        if (alreadyExists) continue;

        BatchItem item;
        item.filePath = path;
        item.fileName = PathFindFileNameW(path.c_str());

        WIN32_FILE_ATTRIBUTE_DATA fad;
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
            ULARGE_INTEGER li;
            li.LowPart = fad.nFileSizeLow;
            li.HighPart = fad.nFileSizeHigh;
            item.fileSize = li.QuadPart;
        }

        // 고속 해상도 판별
        UINT w = 0, h = 0;
        if (CustomImageDecoders::IsCustomFormat(path)) {
            HBITMAP hB = CustomImageDecoders::Decode(path, w, h);
            if (hB) DeleteObject(hB);
        } else {
            IWICImagingFactory* pF = nullptr;
            if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pF))) && pF) {
                IWICBitmapDecoder* pDec = nullptr;
                if (SUCCEEDED(pF->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &pDec)) && pDec) {
                    IWICBitmapFrameDecode* pFm = nullptr;
                    if (SUCCEEDED(pDec->GetFrame(0, &pFm)) && pFm) {
                        pFm->GetSize(&w, &h);
                        pFm->Release();
                    }
                    pDec->Release();
                }
                pF->Release();
            }
        }
        item.origW = w;
        item.origH = h;

        int idx = (int)m_items.size();
        m_items.push_back(item);

        LVITEMW lvi = { sizeof(LVITEMW) };
        lvi.mask = LVIF_TEXT;
        lvi.iItem = idx;

        wchar_t szNum[32];
        swprintf_s(szNum, L"%d", idx + 1);
        lvi.pszText = szNum;
        ListView_InsertItem(m_hListView, &lvi);

        ListView_SetItemText(m_hListView, idx, 1, (LPWSTR)item.fileName.c_str());

        wchar_t szDim[64];
        swprintf_s(szDim, L"%u x %u", item.origW, item.origH);
        ListView_SetItemText(m_hListView, idx, 2, szDim);

        std::wstring szSize = FormatFileSize(item.fileSize);
        ListView_SetItemText(m_hListView, idx, 3, (LPWSTR)szSize.c_str());

        ListView_SetItemText(m_hListView, idx, 4, (LPWSTR)item.status.c_str());
    }

    wchar_t szSt[128];
    swprintf_s(szSt, L"총 %d 개 이미지 로드됨", (int)m_items.size());
    SetWindowTextW(m_hLblStatus, szSt);
}

void ImageBatchDialog::AddFolderToList(const std::wstring& folder) {
    std::wstring searchPattern = folder + L"\\*.*";
    WIN32_FIND_DATAW fd;
    HANDLE hFind = FindFirstFileW(searchPattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;

    std::vector<std::wstring> files;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            std::wstring fullPath = folder + L"\\" + fd.cFileName;
            files.push_back(fullPath);
        }
    } while (FindNextFileW(hFind, &fd));
    FindClose(hFind);

    AddFilesToList(files);
}

void ImageBatchDialog::RemoveSelectedItems() {
    int sel = ListView_GetNextItem(m_hListView, -1, LVNI_SELECTED);
    if (sel < 0 || sel >= (int)m_items.size()) return;

    m_items.erase(m_items.begin() + sel);
    ListView_DeleteItem(m_hListView, sel);

    for (int i = 0; i < (int)m_items.size(); ++i) {
        wchar_t szNum[32];
        swprintf_s(szNum, L"%d", i + 1);
        ListView_SetItemText(m_hListView, i, 0, szNum);
    }

    if (m_items.empty()) {
        m_selectedItemIndex = -1;
        if (m_hPreviewOrigBmp) {
            DeleteObject(m_hPreviewOrigBmp);
            m_hPreviewOrigBmp = nullptr;
        }
        if (m_hPreviewNewBmp) {
            DeleteObject(m_hPreviewNewBmp);
            m_hPreviewNewBmp = nullptr;
        }
        InvalidateRect(m_hWnd, &m_rcPreviewOrig, TRUE);
        InvalidateRect(m_hWnd, &m_rcPreviewNew, TRUE);
    } else {
        int nextSel = (std::min)(sel, (int)m_items.size() - 1);
        ListView_SetItemState(m_hListView, nextSel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        m_selectedItemIndex = nextSel;
        UpdatePreview();
    }
}

void ImageBatchDialog::ClearList() {
    m_items.clear();
    ListView_DeleteAllItems(m_hListView);
    m_selectedItemIndex = -1;
    if (m_hPreviewOrigBmp) {
        DeleteObject(m_hPreviewOrigBmp);
        m_hPreviewOrigBmp = nullptr;
    }
    if (m_hPreviewNewBmp) {
        DeleteObject(m_hPreviewNewBmp);
        m_hPreviewNewBmp = nullptr;
    }
    InvalidateRect(m_hWnd, &m_rcPreviewOrig, TRUE);
    InvalidateRect(m_hWnd, &m_rcPreviewNew, TRUE);
    SetWindowTextW(m_hLblStatus, L"목록이 비워졌습니다.");
}

void ImageBatchDialog::ReadOptionsFromUI() {
    m_options.enableResize = (Button_GetCheck(m_hChkResize) == BST_CHECKED);
    if (Button_GetCheck(m_hRadPct) == BST_CHECKED) {
        m_options.resizeMode = BatchResizeMode::Percent;
    } else if (Button_GetCheck(m_hRadExact) == BST_CHECKED) {
        m_options.resizeMode = BatchResizeMode::ExactPixels;
    } else {
        m_options.resizeMode = BatchResizeMode::Axis;
    }

    wchar_t buf[256];
    GetWindowTextW(m_hEdtPct, buf, 256);
    m_options.percent = _wtoi(buf);
    if (m_options.percent <= 0) m_options.percent = 50;

    GetWindowTextW(m_hEdtWidth, buf, 256);
    m_options.exactW = _wtoi(buf);
    if (m_options.exactW <= 0) m_options.exactW = 1920;

    GetWindowTextW(m_hEdtHeight, buf, 256);
    m_options.exactH = _wtoi(buf);
    if (m_options.exactH <= 0) m_options.exactH = 1080;

    m_options.keepAspect = (Button_GetCheck(m_hChkAspect) == BST_CHECKED);

    m_options.axisType = (BatchAxisType)SendMessageW(m_hCmbAxis, CB_GETCURSEL, 0, 0);
    GetWindowTextW(m_hEdtAxis, buf, 256);
    m_options.axisPixels = _wtoi(buf);
    if (m_options.axisPixels <= 0) m_options.axisPixels = 1920;

    // 회전 및 반전
    int rotIdx = (int)SendMessageW(m_hCmbRotate, CB_GETCURSEL, 0, 0);
    switch (rotIdx) {
    case 1: m_options.rotation = 90; break;
    case 2: m_options.rotation = 180; break;
    case 3: m_options.rotation = 270; break;
    default: m_options.rotation = 0; break;
    }
    bool chkH = (Button_GetCheck(m_hChkFlipH) == BST_CHECKED);
    bool chkV = (Button_GetCheck(m_hChkFlipV) == BST_CHECKED);
    if (rotIdx == 4) chkH = true; // 콤보박스 좌우 반전
    if (rotIdx == 5) chkV = true; // 콤보박스 상하 반전
    m_options.flipH = chkH;
    m_options.flipV = chkV;

    // 포맷 및 품질
    m_options.format = (BatchFormat)SendMessageW(m_hCmbFormat, CB_GETCURSEL, 0, 0);
    GetWindowTextW(m_hEdtQuality, buf, 256);
    m_options.jpegQuality = _wtoi(buf);
    if (m_options.jpegQuality <= 0) m_options.jpegQuality = 90;
    if (m_options.jpegQuality > 100) m_options.jpegQuality = 100;

    // 저장 위치
    m_options.sameFolder = (Button_GetCheck(m_hRadDestSame) == BST_CHECKED);
    GetWindowTextW(m_hEdtDestPath, buf, 256);
    m_options.customFolder = buf;

    // 파일명
    if (Button_GetCheck(m_hRadNameOrig) == BST_CHECKED) m_options.namingRule = 0;
    else if (Button_GetCheck(m_hRadNamePrefix) == BST_CHECKED) m_options.namingRule = 1;
    else if (Button_GetCheck(m_hRadNameSuffix) == BST_CHECKED) m_options.namingRule = 2;
    else m_options.namingRule = 3;

    GetWindowTextW(m_hEdtPrefix, buf, 256);
    m_options.prefix = buf;
    GetWindowTextW(m_hEdtSuffix, buf, 256);
    m_options.suffix = buf;
    GetWindowTextW(m_hEdtSeqBase, buf, 256);
    m_options.seqBase = buf;

    UpdateOptionControlsEnableState();
}

void ImageBatchDialog::UpdateOptionControlsEnableState() {
    bool enableResize = (Button_GetCheck(m_hChkResize) == BST_CHECKED);
    EnableWindow(m_hRadPct, enableResize);
    EnableWindow(m_hRadExact, enableResize);
    EnableWindow(m_hRadAxis, enableResize);

    bool isPct = enableResize && (Button_GetCheck(m_hRadPct) == BST_CHECKED);
    bool isExact = enableResize && (Button_GetCheck(m_hRadExact) == BST_CHECKED);
    bool isAxis = enableResize && (Button_GetCheck(m_hRadAxis) == BST_CHECKED);

    EnableWindow(m_hEdtPct, isPct);
    EnableWindow(m_hEdtWidth, isExact);
    EnableWindow(m_hEdtHeight, isExact);
    EnableWindow(m_hChkAspect, isExact);
    EnableWindow(m_hCmbAxis, isAxis);
    EnableWindow(m_hEdtAxis, isAxis);

    bool isCustomDest = (Button_GetCheck(m_hRadDestCustom) == BST_CHECKED);
    EnableWindow(m_hEdtDestPath, isCustomDest);
    EnableWindow(m_hBtnDestBrowse, isCustomDest);

    bool isPrefix = (Button_GetCheck(m_hRadNamePrefix) == BST_CHECKED);
    bool isSuffix = (Button_GetCheck(m_hRadNameSuffix) == BST_CHECKED);
    bool isSeq = (Button_GetCheck(m_hRadNameSeq) == BST_CHECKED);
    EnableWindow(m_hEdtPrefix, isPrefix);
    EnableWindow(m_hEdtSuffix, isSuffix);
    EnableWindow(m_hEdtSeqBase, isSeq);

    int fmt = (int)SendMessageW(m_hCmbFormat, CB_GETCURSEL, 0, 0);
    EnableWindow(m_hEdtQuality, (fmt == 0 || fmt == 1));
}

void ImageBatchDialog::UpdatePreview() {
    if (m_hPreviewOrigBmp) {
        DeleteObject(m_hPreviewOrigBmp);
        m_hPreviewOrigBmp = nullptr;
    }
    if (m_hPreviewNewBmp) {
        DeleteObject(m_hPreviewNewBmp);
        m_hPreviewNewBmp = nullptr;
    }

    if (m_selectedItemIndex < 0 || m_selectedItemIndex >= (int)m_items.size()) {
        InvalidateRect(m_hWnd, &m_rcPreviewOrig, TRUE);
        InvalidateRect(m_hWnd, &m_rcPreviewNew, TRUE);
        return;
    }

    ReadOptionsFromUI();
    const auto& item = m_items[m_selectedItemIndex];

    UINT rawW = 0, rawH = 0;
    HBITMAP hRaw = nullptr;
    bool hasAlpha = false;
    bool needDeleteRaw = false;
    std::shared_ptr<LoadedImage> loadedHolder = nullptr;

    if (CustomImageDecoders::IsCustomFormat(item.filePath)) {
        hRaw = CustomImageDecoders::Decode(item.filePath, rawW, rawH);
        needDeleteRaw = true;
    } else {
        loadedHolder = ImageEngine::Instance().LoadImageFile(item.filePath);
        if (loadedHolder && !loadedHolder->frames.empty()) {
            rawW = loadedHolder->frames[0].width;
            rawH = loadedHolder->frames[0].height;
            hRaw = loadedHolder->frames[0].hBitmap;
            hasAlpha = loadedHolder->frames[0].hasAlpha;
        }
    }

    if (!hRaw || rawW == 0 || rawH == 0) {
        if (needDeleteRaw && hRaw) DeleteObject(hRaw);
        InvalidateRect(m_hWnd, &m_rcPreviewOrig, TRUE);
        InvalidateRect(m_hWnd, &m_rcPreviewNew, TRUE);
        return;
    }

    m_prevOrigW = rawW;
    m_prevOrigH = rawH;
    m_prevHasAlpha = hasAlpha;

    // 1. 목표 크기 계산
    UINT dstW = rawW;
    UINT dstH = rawH;

    if (m_options.enableResize) {
        switch (m_options.resizeMode) {
        case BatchResizeMode::Percent:
            dstW = (std::max)(1u, (UINT)(rawW * m_options.percent / 100));
            dstH = (std::max)(1u, (UINT)(rawH * m_options.percent / 100));
            break;
        case BatchResizeMode::ExactPixels:
            if (m_options.keepAspect) {
                float scale = (std::min)((float)m_options.exactW / rawW, (float)m_options.exactH / rawH);
                dstW = (std::max)(1u, (UINT)(rawW * scale));
                dstH = (std::max)(1u, (UINT)(rawH * scale));
            } else {
                dstW = (std::max)(1u, (UINT)m_options.exactW);
                dstH = (std::max)(1u, (UINT)m_options.exactH);
            }
            break;
        case BatchResizeMode::Axis: {
            switch (m_options.axisType) {
            case BatchAxisType::Width:
                dstW = (std::max)(1u, (UINT)m_options.axisPixels);
                dstH = (std::max)(1u, (UINT)round((double)m_options.axisPixels * rawH / rawW));
                break;
            case BatchAxisType::Height:
                dstH = (std::max)(1u, (UINT)m_options.axisPixels);
                dstW = (std::max)(1u, (UINT)round((double)m_options.axisPixels * rawW / rawH));
                break;
            case BatchAxisType::LongEdge: {
                if (rawW >= rawH) {
                    dstW = (std::max)(1u, (UINT)m_options.axisPixels);
                    dstH = (std::max)(1u, (UINT)round((double)m_options.axisPixels * rawH / rawW));
                } else {
                    dstH = (std::max)(1u, (UINT)m_options.axisPixels);
                    dstW = (std::max)(1u, (UINT)round((double)m_options.axisPixels * rawW / rawH));
                }
                break;
            }
            case BatchAxisType::ShortEdge: {
                if (rawW <= rawH) {
                    dstW = (std::max)(1u, (UINT)m_options.axisPixels);
                    dstH = (std::max)(1u, (UINT)round((double)m_options.axisPixels * rawH / rawW));
                } else {
                    dstH = (std::max)(1u, (UINT)m_options.axisPixels);
                    dstW = (std::max)(1u, (UINT)round((double)m_options.axisPixels * rawW / rawH));
                }
                break;
            }
            }
            break;
        }
        }
    }

    if (m_options.rotation == 90 || m_options.rotation == 270) {
        m_prevNewW = dstH;
        m_prevNewH = dstW;
    } else {
        m_prevNewW = dstW;
        m_prevNewH = dstH;
    }

    HDC hdcScreen = GetDC(nullptr);

    // 2. [원본 이미지 미리보기 비트맵 생성] (m_rcPreviewOrig 크기에 맞게 꽉 채움)
    int maxOrigW = (m_rcPreviewOrig.right - m_rcPreviewOrig.left) - 20;
    int maxOrigH = (m_rcPreviewOrig.bottom - m_rcPreviewOrig.top) - 50;
    if (maxOrigW < 50) maxOrigW = 50;
    if (maxOrigH < 50) maxOrigH = 50;

    float oScale = (std::min)((float)maxOrigW / rawW, (float)maxOrigH / rawH);
    int oW = (std::max)(1, (int)(rawW * oScale));
    int oH = (std::max)(1, (int)(rawH * oScale));

    BITMAPINFO bmiOrig = {};
    bmiOrig.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmiOrig.bmiHeader.biWidth = oW;
    bmiOrig.bmiHeader.biHeight = -oH;
    bmiOrig.bmiHeader.biPlanes = 1;
    bmiOrig.bmiHeader.biBitCount = 32;
    bmiOrig.bmiHeader.biCompression = BI_RGB;

    void* pBitsOrig = nullptr;
    m_hPreviewOrigBmp = CreateDIBSection(hdcScreen, &bmiOrig, DIB_RGB_COLORS, &pBitsOrig, nullptr, 0);
    if (m_hPreviewOrigBmp) {
        HDC hdcMem = CreateCompatibleDC(hdcScreen);
        HGDIOBJ oldMemBm = SelectObject(hdcMem, m_hPreviewOrigBmp);

        RECT rcDst = { 0, 0, oW, oH };
        FillRect(hdcMem, &rcDst, GetBatchCheckerBrush());

        HDC hdcSrc = CreateCompatibleDC(hdcScreen);
        HGDIOBJ oldSrcBm = SelectObject(hdcSrc, hRaw);

        SetStretchBltMode(hdcMem, HALFTONE);
        SetBrushOrgEx(hdcMem, 0, 0, nullptr);

        if (hasAlpha) {
            BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
            GdiAlphaBlend(hdcMem, 0, 0, oW, oH, hdcSrc, 0, 0, rawW, rawH, bf);
        } else {
            StretchBlt(hdcMem, 0, 0, oW, oH, hdcSrc, 0, 0, rawW, rawH, SRCCOPY);
        }

        SelectObject(hdcSrc, oldSrcBm);
        DeleteDC(hdcSrc);
        SelectObject(hdcMem, oldMemBm);
        DeleteDC(hdcMem);
    }

    // 3. [변환 예정 이미지 미리보기 비트맵 생성] (화면에 표시된 원본 크기 배율을 기준으로 조정)
    int maxNewW = (m_rcPreviewNew.right - m_rcPreviewNew.left) - 20;
    int maxNewH = (m_rcPreviewNew.bottom - m_rcPreviewNew.top) - 50;
    if (maxNewW < 50) maxNewW = 50;
    if (maxNewH < 50) maxNewH = 50;

    // 원본 캔버스 표시 배율(oScale)을 기준으로 변경 이미지 표시 크기를 계산
    int nW = (int)round(m_prevNewW * oScale);
    int nH = (int)round(m_prevNewH * oScale);

    // 확대로 인해 변환 캔버스 영역을 초과하는 경우에만 캔버스 최대치로 스케일다운
    if (nW > maxNewW || nH > maxNewH) {
        float fitScale = (std::min)((float)maxNewW / m_prevNewW, (float)maxNewH / m_prevNewH);
        nW = (std::max)(1, (int)(m_prevNewW * fitScale));
        nH = (std::max)(1, (int)(m_prevNewH * fitScale));
    }
    if (nW < 1) nW = 1;
    if (nH < 1) nH = 1;

    // 3. [변환 예정 이미지 미리보기 비트맵 생성] (단일 통합 변환 엔진 호출)
    m_hPreviewNewBmp = RenderTransformedBitmap(
        hRaw, rawW, rawH,
        (UINT)nW, (UINT)nH,
        m_options.rotation, m_options.flipH, m_options.flipV,
        hasAlpha,
        /*isCheckerBg=*/ true,
        /*isOpaqueJpeg=*/ (m_options.format == BatchFormat::JPG)
    );

    ReleaseDC(nullptr, hdcScreen);
    if (needDeleteRaw && hRaw) {
        DeleteObject(hRaw);
    }

    InvalidateRect(m_hWnd, &m_rcPreviewOrig, TRUE);
    InvalidateRect(m_hWnd, &m_rcPreviewNew, TRUE);
}

void ImageBatchDialog::RenderPreview(HDC hdc) {
    if (m_selectedItemIndex < 0 || m_selectedItemIndex >= (int)m_items.size()) {
        RenderSinglePreview(hdc, m_rcPreviewOrig, L"원본 이미지", nullptr, L"");
        RenderSinglePreview(hdc, m_rcPreviewNew, L"변환 예정 미리보기", nullptr, L"");
        return;
    }

    const auto& it = m_items[m_selectedItemIndex];
    wchar_t origSub[128];
    swprintf_s(origSub, L"%u x %u (%s)", m_prevOrigW, m_prevOrigH, FormatFileSize(it.fileSize).c_str());

    std::wstring extStr = L"";
    switch (m_options.format) {
    case BatchFormat::Original: extStr = L"원본 포맷 유지"; break;
    case BatchFormat::JPG: extStr = L"JPG (품질: " + std::to_wstring(m_options.jpegQuality) + L"%)"; break;
    case BatchFormat::PNG: extStr = L"PNG"; break;
    case BatchFormat::BMP: extStr = L"BMP"; break;
    case BatchFormat::TIFF: extStr = L"TIFF"; break;
    }

    wchar_t newSub[128];
    swprintf_s(newSub, L"%u x %u (%s)", m_prevNewW, m_prevNewH, extStr.c_str());

    RenderSinglePreview(hdc, m_rcPreviewOrig, L"[원본 이미지]", m_hPreviewOrigBmp, origSub);
    RenderSinglePreview(hdc, m_rcPreviewNew, L"[변환 예정 미리보기]", m_hPreviewNewBmp, newSub);
}

void ImageBatchDialog::RenderSinglePreview(HDC hdc, const RECT& rc, const wchar_t* title, HBITMAP hBmp, const std::wstring& subInfo) {
    if (rc.right <= rc.left || rc.bottom <= rc.top) return;

    FillRect(hdc, &rc, EasyPicTheme::WhiteBrush());

    RECT rcBox = rc;
    HPEN hBoxPen = CreatePen(PS_SOLID, 1, EasyPicTheme::kCardBorder);
    HGDIOBJ oldBoxPen = SelectObject(hdc, hBoxPen);
    HGDIOBJ oldBoxBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rcBox.left, rcBox.top, rcBox.right, rcBox.bottom);
    SelectObject(hdc, oldBoxBrush);
    SelectObject(hdc, oldBoxPen);
    DeleteObject(hBoxPen);

    // 헤더 타이틀 영역
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, EasyPicTheme::kText);
    SelectObject(hdc, m_hFontBold);

    RECT rcTitle = rc;
    rcTitle.left += 10;
    rcTitle.top += 8;
    rcTitle.bottom = rcTitle.top + 22;
    DrawTextW(hdc, title, -1, &rcTitle, DT_LEFT | DT_SINGLELINE);

    // 우측 서브 인포 텍스트
    if (!subInfo.empty()) {
        SelectObject(hdc, m_hFont);
        SetTextColor(hdc, EasyPicTheme::kSub);
        RECT rcSub = rc;
        rcSub.right -= 12;
        rcSub.top += 8;
        rcSub.bottom = rcSub.top + 22;
        DrawTextW(hdc, subInfo.c_str(), -1, &rcSub, DT_RIGHT | DT_SINGLELINE);
    }

    if (!hBmp) {
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, EasyPicTheme::kSub);
        SelectObject(hdc, m_hFont);
        RECT rcText = rc;
        rcText.top += 30;
        DrawTextW(hdc, L"이미지가 선택되지 않았습니다.", -1, &rcText, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }

    BITMAP bm;
    GetObjectW(hBmp, sizeof(bm), &bm);
    int bmpW = bm.bmWidth;
    int bmpH = bm.bmHeight;

    int canvasW = (rc.right - rc.left) - 16;
    int canvasH = (rc.bottom - rc.top) - 40;
    int dstX = rc.left + 8 + (canvasW - bmpW) / 2;
    int dstY = rc.top + 32 + (canvasH - bmpH) / 2;

    HDC hdcMem = CreateCompatibleDC(hdc);
    HGDIOBJ oldBm = SelectObject(hdcMem, hBmp);

    BitBlt(hdc, dstX, dstY, bmpW, bmpH, hdcMem, 0, 0, SRCCOPY);

    SelectObject(hdcMem, oldBm);
    DeleteDC(hdcMem);
}

bool ImageBatchDialog::ProcessSingleItem(const BatchItem& item, const BatchOptions& opts, int seqIndex, std::wstring& outMsg) {
    UINT rawW = 0, rawH = 0;
    HBITMAP hRaw = nullptr;
    bool hasAlpha = false;

    // 1. 디코딩 (파일 핸들 즉시 해제 및 32bpp DIB 메모리 비트맵 획득)
    if (CustomImageDecoders::IsCustomFormat(item.filePath)) {
        hRaw = CustomImageDecoders::Decode(item.filePath, rawW, rawH);
    } else {
        auto loaded = ImageEngine::Instance().LoadImageFile(item.filePath);
        if (loaded && !loaded->frames.empty()) {
            rawW = loaded->frames[0].width;
            rawH = loaded->frames[0].height;
            hasAlpha = loaded->frames[0].hasAlpha;
            hRaw = (HBITMAP)CopyImage(loaded->frames[0].hBitmap, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);
        }
    }

    if (!hRaw || rawW == 0 || rawH == 0) {
        if (hRaw) DeleteObject(hRaw);
        outMsg = L"디코딩 실패";
        return false;
    }

    IWICImagingFactory* pFactory = nullptr;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pFactory));

    // 2. 크기 계산
    UINT dstW = rawW;
    UINT dstH = rawH;
    if (opts.enableResize) {
        switch (opts.resizeMode) {
        case BatchResizeMode::Percent:
            dstW = (std::max)(1u, (UINT)(rawW * opts.percent / 100));
            dstH = (std::max)(1u, (UINT)(rawH * opts.percent / 100));
            break;
        case BatchResizeMode::ExactPixels:
            if (opts.keepAspect) {
                float scale = (std::min)((float)opts.exactW / rawW, (float)opts.exactH / rawH);
                dstW = (std::max)(1u, (UINT)(rawW * scale));
                dstH = (std::max)(1u, (UINT)(rawH * scale));
            } else {
                dstW = (std::max)(1u, (UINT)opts.exactW);
                dstH = (std::max)(1u, (UINT)opts.exactH);
            }
            break;
        case BatchResizeMode::Axis: {
            switch (opts.axisType) {
            case BatchAxisType::Width:
                dstW = (std::max)(1u, (UINT)opts.axisPixels);
                dstH = (std::max)(1u, (UINT)round((double)opts.axisPixels * rawH / rawW));
                break;
            case BatchAxisType::Height:
                dstH = (std::max)(1u, (UINT)opts.axisPixels);
                dstW = (std::max)(1u, (UINT)round((double)opts.axisPixels * rawW / rawH));
                break;
            case BatchAxisType::LongEdge: {
                if (rawW >= rawH) {
                    dstW = (std::max)(1u, (UINT)opts.axisPixels);
                    dstH = (std::max)(1u, (UINT)round((double)opts.axisPixels * rawH / rawW));
                } else {
                    dstH = (std::max)(1u, (UINT)opts.axisPixels);
                    dstW = (std::max)(1u, (UINT)round((double)opts.axisPixels * rawW / rawH));
                }
                break;
            }
            case BatchAxisType::ShortEdge: {
                if (rawW <= rawH) {
                    dstW = (std::max)(1u, (UINT)opts.axisPixels);
                    dstH = (std::max)(1u, (UINT)round((double)opts.axisPixels * rawH / rawW));
                } else {
                    dstH = (std::max)(1u, (UINT)opts.axisPixels);
                    dstW = (std::max)(1u, (UINT)round((double)opts.axisPixels * rawW / rawH));
                }
                break;
            }
            }
            break;
        }
        }
    }

    // 3. 최종 크기 계산 (회전 90, 270도 적용 시 폭과 높이 교환)
    UINT finalW = dstW;
    UINT finalH = dstH;
    if (opts.rotation == 90 || opts.rotation == 270) {
        finalW = dstH;
        finalH = dstW;
    }

    // 4. 변환 실행: 화면 미리보기와 100% 동일한 단일 통합 변환 엔진 호출!
    bool isOpaqueJpeg = (opts.format == BatchFormat::JPG);
    HBITMAP hFinal = RenderTransformedBitmap(
        hRaw, rawW, rawH,
        finalW, finalH,
        opts.rotation, opts.flipH, opts.flipV,
        hasAlpha,
        /*isCheckerBg=*/ false,
        /*isOpaqueJpeg=*/ isOpaqueJpeg
    );
    DeleteObject(hRaw);

    if (!hFinal) {
        if (pFactory) pFactory->Release();
        outMsg = L"변환 실패";
        return false;
    }

    // 5. 출력 디렉토리 및 파일명 계산
    std::wstring outDir;
    if (opts.sameFolder || opts.customFolder.empty()) {
        wchar_t dirBuf[MAX_PATH];
        wcscpy_s(dirBuf, item.filePath.c_str());
        PathRemoveFileSpecW(dirBuf);
        outDir = dirBuf;
    } else {
        outDir = opts.customFolder;
    }
    SHCreateDirectoryExW(nullptr, outDir.c_str(), nullptr);
    m_lastOutDir = outDir;

    std::wstring baseNameOnly = item.fileName;
    LPCWSTR ext = PathFindExtensionW(item.filePath.c_str());
    if (ext) {
        size_t pos = baseNameOnly.rfind(L'.');
        if (pos != std::wstring::npos) baseNameOnly = baseNameOnly.substr(0, pos);
    }

    std::wstring newBaseName;
    switch (opts.namingRule) {
    case 1: newBaseName = opts.prefix + baseNameOnly; break;
    case 2: newBaseName = baseNameOnly + opts.suffix; break;
    case 3: {
        wchar_t szNum[32];
        swprintf_s(szNum, L"%03d", seqIndex);
        newBaseName = opts.seqBase + szNum;
        break;
    }
    default: newBaseName = baseNameOnly; break;
    }

    GUID containerFormat = GUID_ContainerFormatJpeg;
    std::wstring newExt = L".jpg";

    switch (opts.format) {
    case BatchFormat::Original: {
        if (ext) {
            newExt = ext;
            std::transform(newExt.begin(), newExt.end(), newExt.begin(), ::towlower);
            if (newExt == L".png") containerFormat = GUID_ContainerFormatPng;
            else if (newExt == L".bmp") containerFormat = GUID_ContainerFormatBmp;
            else if (newExt == L".tif" || newExt == L".tiff") containerFormat = GUID_ContainerFormatTiff;
            else {
                containerFormat = GUID_ContainerFormatJpeg;
                newExt = L".jpg";
            }
        }
        break;
    }
    case BatchFormat::JPG:  containerFormat = GUID_ContainerFormatJpeg; newExt = L".jpg"; break;
    case BatchFormat::PNG:  containerFormat = GUID_ContainerFormatPng;  newExt = L".png"; break;
    case BatchFormat::BMP:  containerFormat = GUID_ContainerFormatBmp;  newExt = L".bmp"; break;
    case BatchFormat::TIFF: containerFormat = GUID_ContainerFormatTiff; newExt = L".tif"; break;
    }

    // 동일한 파일명이 이미 존재할 경우 (1), (2), (3)... 형태로 자동 넘버링하여 기존 파일 보호
    std::wstring finalOutPath = outDir + L"\\" + newBaseName + newExt;
    if (PathFileExistsW(finalOutPath.c_str())) {
        int copyIndex = 1;
        while (true) {
            std::wstring candidate = outDir + L"\\" + newBaseName + L" (" + std::to_wstring(copyIndex) + L")" + newExt;
            if (!PathFileExistsW(candidate.c_str())) {
                finalOutPath = candidate;
                break;
            }
            copyIndex++;
        }
    }
    std::wstring tempSavePath = finalOutPath + L".tmp_" + std::to_wstring(seqIndex) + L"_" + std::to_wstring(GetTickCount64());

    // 6. 인코딩 및 파일 저장
    if (!pFactory) {
        DeleteObject(hFinal);
        outMsg = L"WIC 팩토리 오류";
        return false;
    }

    IWICStream* pStream = nullptr;
    HRESULT hr = pFactory->CreateStream(&pStream);
    if (FAILED(hr) || !pStream) {
        DeleteObject(hFinal);
        pFactory->Release();
        outMsg = L"스트림 생성 실패";
        return false;
    }

    hr = pStream->InitializeFromFilename(tempSavePath.c_str(), GENERIC_WRITE);
    if (FAILED(hr)) {
        DeleteObject(hFinal);
        pStream->Release();
        pFactory->Release();
        outMsg = L"출력 파일 생성 실패(권한 부족)";
        return false;
    }

    IWICBitmapEncoder* pEncoder = nullptr;
    hr = pFactory->CreateEncoder(containerFormat, nullptr, &pEncoder);
    if (SUCCEEDED(hr) && pEncoder) {
        hr = pEncoder->Initialize(pStream, WICBitmapEncoderNoCache);
        if (SUCCEEDED(hr)) {
            IWICBitmapFrameEncode* pFrameEncode = nullptr;
            IPropertyBag2* pPropBag = nullptr;
            hr = pEncoder->CreateNewFrame(&pFrameEncode, &pPropBag);
            if (SUCCEEDED(hr) && pFrameEncode) {
                if (containerFormat == GUID_ContainerFormatJpeg && pPropBag) {
                    VARIANT var;
                    VariantInit(&var);
                    var.vt = VT_R4;
                    var.fltVal = (float)opts.jpegQuality / 100.0f;
                    PROPBAG2 prop = {};
                    prop.pstrName = (LPOLESTR)L"ImageQuality";
                    pPropBag->Write(1, &prop, &var);
                    VariantClear(&var);
                }

                hr = pFrameEncode->Initialize(pPropBag);
                if (SUCCEEDED(hr)) {
                    pFrameEncode->SetSize(finalW, finalH);

                    if (containerFormat == GUID_ContainerFormatJpeg) {
                        WICPixelFormatGUID encFmt = GUID_WICPixelFormat24bppBGR;
                        pFrameEncode->SetPixelFormat(&encFmt);

                        UINT stride24 = 0;
                        auto bgrBuf = ConvertTo24bppWithAlphaBlend(hFinal, finalW, finalH, stride24);
                        hr = pFrameEncode->WritePixels(finalH, stride24, (UINT)bgrBuf.size(), bgrBuf.data());
                    } else {
                        WICPixelFormatGUID encFmt = GUID_WICPixelFormat32bppBGRA;
                        pFrameEncode->SetPixelFormat(&encFmt);

                        DIBSECTION dsFinal;
                        if (GetObjectW(hFinal, sizeof(dsFinal), &dsFinal) && dsFinal.dsBm.bmBits) {
                            UINT stride32 = finalW * 4;
                            UINT bufSize32 = stride32 * finalH;
                            hr = pFrameEncode->WritePixels(finalH, stride32, bufSize32, (BYTE*)dsFinal.dsBm.bmBits);
                        }
                    }

                    if (SUCCEEDED(hr)) {
                        pFrameEncode->Commit();
                        pEncoder->Commit();
                    }
                }
                if (pPropBag) pPropBag->Release();
                pFrameEncode->Release();
            }
        }
        pEncoder->Release();
    }

    pStream->Release();
    pFactory->Release();
    DeleteObject(hFinal);

    // 7. 원본 파일 안전 교체 및 트랜잭션 반영
    if (SUCCEEDED(hr)) {
        BOOL moved = MoveFileExW(tempSavePath.c_str(), finalOutPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED);
        if (!moved) {
            moved = CopyFileW(tempSavePath.c_str(), finalOutPath.c_str(), FALSE);
            DeleteFileW(tempSavePath.c_str());
        }
        if (moved) {
            std::wstring savedFileName = PathFindFileNameW(finalOutPath.c_str());
            outMsg = L"완료 (" + savedFileName + L")";
            return true;
        } else {
            DWORD err = GetLastError();
            DeleteFileW(tempSavePath.c_str());
            wchar_t bufErr[64];
            swprintf_s(bufErr, L"저장 실패(오류 %u)", err);
            outMsg = bufErr;
            return false;
        }
    } else {
        DeleteFileW(tempSavePath.c_str());
        outMsg = L"인코딩 오류";
        return false;
    }
}

void ImageBatchDialog::StartConversion(bool selectedOnly) {
    if (m_isConverting) return;
    if (m_items.empty()) {
        MessageBoxW(m_hWnd, L"변환할 이미지가 목록에 없습니다.", L"알림", MB_ICONINFORMATION);
        return;
    }

    ReadOptionsFromUI();

    if (selectedOnly) {
        if (m_selectedItemIndex < 0 || m_selectedItemIndex >= (int)m_items.size()) {
            MessageBoxW(m_hWnd, L"목록에서 적용할 이미지를 먼저 선택하세요.", L"알림", MB_ICONINFORMATION);
            return;
        }
    }

    m_isConverting = true;
    EnableWindow(m_hBtnConvertSel, FALSE);
    EnableWindow(m_hBtnConvertAll, FALSE);

    if (m_workerThread.joinable()) m_workerThread.join();

    m_workerThread = std::thread(&ImageBatchDialog::ConversionWorker, this, selectedOnly, m_options, m_items);
}

void ImageBatchDialog::ConversionWorker(bool selectedOnly, BatchOptions opts, std::vector<BatchItem> items) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    int totalCount = selectedOnly ? 1 : (int)items.size();
    int startIndex = selectedOnly ? m_selectedItemIndex : 0;
    int endIndex = selectedOnly ? (m_selectedItemIndex + 1) : (int)items.size();

    int successCount = 0;
    for (int i = startIndex; i < endIndex && m_isConverting; ++i) {
        std::wstring outMsg;
        bool ok = ProcessSingleItem(items[i], opts, (i - startIndex + 1), outMsg);
        if (ok) successCount++;

        int doneCount = (i - startIndex + 1);
        int pct = doneCount * 100 / totalCount;
        PostMessageW(m_hWnd, WM_BATCH_PROGRESS, (WPARAM)pct, (LPARAM)doneCount);
        PostMessageW(m_hWnd, WM_BATCH_ITEM_DONE, (WPARAM)i, (LPARAM)(new std::wstring(outMsg)));
    }

    PostMessageW(m_hWnd, WM_BATCH_ALL_DONE, (WPARAM)successCount, (LPARAM)totalCount);
    CoUninitialize();
}

LRESULT ImageBatchDialog::HandleMessage(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_SIZE: {
        int w = LOWORD(lParam);
        int h = HIWORD(lParam);
        UpdateLayout(w, h);
        UpdatePreview();
        return 0;
    }

    case WM_ERASEBKGND:
        return 1; // WM_PAINT 더블 버퍼링에서 흰 배경까지 그린다

    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORSCROLLBAR:
        if (HBRUSH hbr = EasyPicTheme::HandleCtlColor(uMsg, wParam, lParam)) {
            return (LRESULT)hbr;
        }
        break;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rcClient = {};
        GetClientRect(hWnd, &rcClient);
        int cw = rcClient.right - rcClient.left;
        int ch = rcClient.bottom - rcClient.top;
        if (cw > 0 && ch > 0) {
            HDC hdcMem = CreateCompatibleDC(hdc);
            HBITMAP hbmMem = CreateCompatibleBitmap(hdc, cw, ch);
            HGDIOBJ oldBm = SelectObject(hdcMem, hbmMem);
            FillRect(hdcMem, &rcClient, EasyPicTheme::WhiteBrush());
            RenderPreview(hdcMem);
            BitBlt(hdc, 0, 0, cw, ch, hdcMem, 0, 0, SRCCOPY);
            SelectObject(hdcMem, oldBm);
            DeleteObject(hbmMem);
            DeleteDC(hdcMem);
        }
        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_DROPFILES: {
        HDROP hDrop = (HDROP)wParam;
        UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
        std::vector<std::wstring> files;
        for (UINT i = 0; i < count; ++i) {
            wchar_t szFile[MAX_PATH];
            DragQueryFileW(hDrop, i, szFile, MAX_PATH);
            if (PathIsDirectoryW(szFile)) {
                AddFolderToList(szFile);
            } else {
                files.push_back(szFile);
            }
        }
        DragFinish(hDrop);
        if (!files.empty()) {
            AddFilesToList(files);
            if (m_selectedItemIndex < 0 && !m_items.empty()) {
                m_selectedItemIndex = 0;
                ListView_SetItemState(m_hListView, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                UpdatePreview();
            }
        }
        return 0;
    }

    case WM_NOTIFY: {
        LPNMHDR pnm = (LPNMHDR)lParam;
        if (pnm->hwndFrom == m_hListView) {
            if (pnm->code == LVN_ITEMCHANGED || pnm->code == NM_CLICK) {
                int sel = ListView_GetNextItem(m_hListView, -1, LVNI_SELECTED);
                if (sel >= 0 && sel < (int)m_items.size() && sel != m_selectedItemIndex) {
                    m_selectedItemIndex = sel;

                    // 선택된 이미지의 원본 해상도를 가로/세로 에디트에 반영
                    m_isUpdatingAspect = true;
                    SetWindowTextW(m_hEdtWidth, std::to_wstring(m_items[sel].origW).c_str());
                    SetWindowTextW(m_hEdtHeight, std::to_wstring(m_items[sel].origH).c_str());
                    m_isUpdatingAspect = false;

                    UpdatePreview();
                }
            }
        }
        break;
    }

    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);

        // 가로세로 비율 유지 양방향 실시간 자동 연동
        if (code == EN_CHANGE && !m_isUpdatingAspect) {
            if (Button_GetCheck(m_hChkAspect) == BST_CHECKED &&
                m_selectedItemIndex >= 0 && m_selectedItemIndex < (int)m_items.size()) {
                const auto& item = m_items[m_selectedItemIndex];
                if (item.origW > 0 && item.origH > 0) {
                    if (id == IDC_BATCH_EDT_WIDTH) {
                        wchar_t bufW[32];
                        GetWindowTextW(m_hEdtWidth, bufW, 32);
                        int newW = _wtoi(bufW);
                        if (newW > 0) {
                            int newH = (int)round((double)newW * item.origH / item.origW);
                            m_isUpdatingAspect = true;
                            SetWindowTextW(m_hEdtHeight, std::to_wstring(newH).c_str());
                            m_isUpdatingAspect = false;
                        }
                    } else if (id == IDC_BATCH_EDT_HEIGHT) {
                        wchar_t bufH[32];
                        GetWindowTextW(m_hEdtHeight, bufH, 32);
                        int newH = _wtoi(bufH);
                        if (newH > 0) {
                            int newW = (int)round((double)newH * item.origW / item.origH);
                            m_isUpdatingAspect = true;
                            SetWindowTextW(m_hEdtWidth, std::to_wstring(newW).c_str());
                            m_isUpdatingAspect = false;
                        }
                    }
                }
            }
            UpdatePreview();
            return 0;
        }

        switch (id) {
        case IDC_BATCH_BTN_ADDFILE: {
            wchar_t szFiles[32768] = { 0 };
            OPENFILENAMEW ofn = { sizeof(OPENFILENAMEW) };
            ofn.hwndOwner = hWnd;
            ofn.lpstrFilter = L"모든 이미지 파일\0*.jpg;*.jpeg;*.png;*.webp;*.bmp;*.gif;*.psd;*.tga;*.tif\0모든 파일 (*.*)\0*.*\0";
            ofn.lpstrFile = szFiles;
            ofn.nMaxFile = 32768;
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
            if (GetOpenFileNameW(&ofn)) {
                std::vector<std::wstring> paths;
                wchar_t* p = szFiles;
                std::wstring dir = p;
                p += dir.length() + 1;
                if (*p == L'\0') {
                    paths.push_back(dir);
                } else {
                    while (*p) {
                        paths.push_back(dir + L"\\" + p);
                        p += wcslen(p) + 1;
                    }
                }
                AddFilesToList(paths);
                if (m_selectedItemIndex < 0 && !m_items.empty()) {
                    m_selectedItemIndex = 0;
                    ListView_SetItemState(m_hListView, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                    UpdatePreview();
                }
            }
            break;
        }

        case IDC_BATCH_BTN_ADDFOLDER: {
            BROWSEINFOW bi = { 0 };
            bi.hwndOwner = hWnd;
            bi.lpszTitle = L"이미지가 포함된 폴더를 선택하세요:";
            bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
            PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
            if (pidl) {
                wchar_t path[MAX_PATH];
                if (SHGetPathFromIDListW(pidl, path)) {
                    AddFolderToList(path);
                    if (m_selectedItemIndex < 0 && !m_items.empty()) {
                        m_selectedItemIndex = 0;
                        ListView_SetItemState(m_hListView, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                        UpdatePreview();
                    }
                }
                CoTaskMemFree(pidl);
            }
            break;
        }

        case IDC_BATCH_BTN_DELFILE:
            RemoveSelectedItems();
            break;

        case IDC_BATCH_BTN_CLEAR:
            ClearList();
            break;

        case IDC_BATCH_CHK_RESIZE:
        case IDC_BATCH_RAD_RESIZE_PCT:
        case IDC_BATCH_RAD_RESIZE_EXACT:
        case IDC_BATCH_RAD_RESIZE_AXIS:
        case IDC_BATCH_CHK_ASPECT:
        case IDC_BATCH_CHK_FLIPH:
        case IDC_BATCH_CHK_FLIPV:
        case IDC_BATCH_RAD_DEST_SAME:
        case IDC_BATCH_RAD_DEST_CUSTOM:
        case IDC_BATCH_RAD_NAME_ORIG:
        case IDC_BATCH_RAD_NAME_PREFIX:
        case IDC_BATCH_RAD_NAME_SUFFIX:
        case IDC_BATCH_RAD_NAME_SEQ:
            UpdateOptionControlsEnableState();
            UpdatePreview();
            break;

        case IDC_BATCH_CMB_ROTATE:
            if (code == CBN_SELCHANGE) {
                int rotIdx = (int)SendMessageW(m_hCmbRotate, CB_GETCURSEL, 0, 0);
                if (rotIdx == 4) {
                    Button_SetCheck(m_hChkFlipH, BST_CHECKED);
                    Button_SetCheck(m_hChkFlipV, BST_UNCHECKED);
                } else if (rotIdx == 5) {
                    Button_SetCheck(m_hChkFlipH, BST_UNCHECKED);
                    Button_SetCheck(m_hChkFlipV, BST_CHECKED);
                }
                UpdateOptionControlsEnableState();
                UpdatePreview();
            }
            break;

        case IDC_BATCH_CMB_FORMAT:
        case IDC_BATCH_CMB_AXIS:
            if (code == CBN_SELCHANGE) {
                UpdateOptionControlsEnableState();
                UpdatePreview();
            }
            break;

        case IDC_BATCH_EDT_PCT:
        case IDC_BATCH_EDT_AXIS:
        case IDC_BATCH_EDT_QUALITY:
            if (code == EN_CHANGE) {
                UpdatePreview();
            }
            break;

        case IDC_BATCH_BTN_DEST_BROWSE: {
            BROWSEINFOW bi = { 0 };
            bi.hwndOwner = hWnd;
            bi.lpszTitle = L"변환된 이미지를 저장할 폴더를 선택하세요:";
            bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
            PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
            if (pidl) {
                wchar_t path[MAX_PATH];
                if (SHGetPathFromIDListW(pidl, path)) {
                    SetWindowTextW(m_hEdtDestPath, path);
                    Button_SetCheck(m_hRadDestCustom, BST_CHECKED);
                    Button_SetCheck(m_hRadDestSame, BST_UNCHECKED);
                }
                CoTaskMemFree(pidl);
            }
            break;
        }

        case IDC_BATCH_BTN_CONVERT_SEL:
            StartConversion(true);
            break;

        case IDC_BATCH_BTN_CONVERT_ALL:
            StartConversion(false);
            break;

        case IDC_BATCH_BTN_CLOSE:
        case IDCANCEL:
            SendMessageW(hWnd, WM_CLOSE, 0, 0);
            break;
        }
        return 0;
    }

    case WM_CLOSE: {
        if (m_isConverting) {
            if (MessageBoxW(hWnd, L"현재 변환 작업이 진행 중입니다. 작업을 중단하고 창을 닫으시겠습니까?", L"알림", MB_ICONQUESTION | MB_YESNO) != IDYES) {
                return 0;
            }
            m_isConverting = false;
        }
        DestroyWindow(hWnd);
        return 0;
    }

    case WM_BATCH_PROGRESS: {
        int pct = (int)wParam;
        int done = (int)lParam;
        SendMessageW(m_hProgressBar, PBM_SETPOS, pct, 0);

        wchar_t buf[128];
        swprintf_s(buf, L"변환 진행 중... (%d / %d 완료, %d%%)", done, (int)m_items.size(), pct);
        SetWindowTextW(m_hLblStatus, buf);
        return 0;
    }

    case WM_BATCH_ITEM_DONE: {
        int idx = (int)wParam;
        std::wstring* pMsg = reinterpret_cast<std::wstring*>(lParam);
        if (idx >= 0 && idx < (int)m_items.size() && pMsg) {
            m_items[idx].status = *pMsg;
            ListView_SetItemText(m_hListView, idx, 4, (LPWSTR)m_items[idx].status.c_str());
        }
        delete pMsg;
        return 0;
    }

    case WM_BATCH_ALL_DONE: {
        int success = (int)wParam;
        int total = (int)lParam;
        m_isConverting = false;

        EnableWindow(m_hBtnConvertSel, TRUE);
        EnableWindow(m_hBtnConvertAll, TRUE);
        SendMessageW(m_hProgressBar, PBM_SETPOS, 100, 0);

        // 캐시 무효화 및 메인 뷰어 실시간 동기화
        ImageEngine::Instance().ClearCache();
        MainWindow::Instance().ReloadCurrentImage();

        wchar_t statusBuf[256];
        swprintf_s(statusBuf, L"총 %d 개 중 %d 개 변환 완료!", total, success);
        SetWindowTextW(m_hLblStatus, statusBuf);

        wchar_t buf[512];
        swprintf_s(buf, L"총 %d 개 중 %d 개 이미지 변환을 성공적으로 완료했습니다.\n\n저장 위치:\n%s\n\n변환된 결과 폴더를 탐색기에서 지금 여시겠습니까?", total, success, m_lastOutDir.c_str());

        if (MessageBoxW(hWnd, buf, L"일괄 변환 완료", MB_ICONINFORMATION | MB_YESNO) == IDYES) {
            if (!m_lastOutDir.empty()) {
                ShellExecuteW(nullptr, L"explore", m_lastOutDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
        }
        return 0;
    }

    case WM_DESTROY: {
        delete this;
        return 0;
    }
    }

    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}
