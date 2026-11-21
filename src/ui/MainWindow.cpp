#include "MainWindow.h"
#include "ExifDialog.h"
#include "SettingsDialog.h"
#include "ImageBatchDialog.h"
#include <commdlg.h>

MainWindow& MainWindow::Instance() {
    static MainWindow instance;
    return instance;
}

MainWindow::MainWindow() {
    SettingsDialog::LoadConfigFromRegistry(m_config);
    m_viewMode = m_config.defaultViewMode;
    ImageEngine::Instance().SetAutoRotate(m_config.autoRotateExif);
}

MainWindow::~MainWindow() {
    if (m_animTimerId) {
        KillTimer(m_hWnd, m_animTimerId);
        m_animTimerId = 0;
    }
}

bool MainWindow::Create(HINSTANCE hInstance, int nCmdShow) {
    m_hInstance = hInstance;

    WNDCLASSEXW wc = { sizeof(WNDCLASSEXW) };
    wc.lpfnWndProc = MainWindow::WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"EasyPic_MainWindowClass";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
    wc.hIconSm = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
    wc.hbrBackground = nullptr; // Double-buffering
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;

    RegisterClassExW(&wc);

    int scrW = GetSystemMetrics(SM_CXSCREEN);
    int scrH = GetSystemMetrics(SM_CYSCREEN);
    int initW = std::min(1200, scrW * 8 / 10);
    int initH = std::min(800, scrH * 8 / 10);
    int posX = (scrW - initW) / 2;
    int posY = (scrH - initH) / 2;

    m_hWnd = CreateWindowExW(
        WS_EX_ACCEPTFILES,
        wc.lpszClassName,
        L"EasyPic - 초고속 이미지 뷰어",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        posX, posY, initW, initH,
        nullptr, nullptr, hInstance, this
    );

    if (!m_hWnd) return false;

    // Windows 10/11 밝은 색상 타이틀바 적용
    BOOL darkMode = FALSE;
    DwmSetWindowAttribute(m_hWnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &darkMode, sizeof(darkMode));

    // Windows 11 세련된 라이트 캡션바 및 다크 텍스트 적용
    COLORREF captionColor = RGB(242, 243, 245);
    COLORREF textColor = RGB(25, 25, 25);
    DwmSetWindowAttribute(m_hWnd, 35 /* DWMWA_CAPTION_COLOR */, &captionColor, sizeof(captionColor));
    DwmSetWindowAttribute(m_hWnd, 36 /* DWMWA_TEXT_COLOR */, &textColor, sizeof(textColor));

    ShowWindow(m_hWnd, nCmdShow);
    UpdateWindow(m_hWnd);

    return true;
}

int MainWindow::Run() {
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}

LRESULT CALLBACK MainWindow::WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    MainWindow* pThis = nullptr;
    if (uMsg == WM_NCCREATE) {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lParam;
        pThis = (MainWindow*)cs->lpCreateParams;
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)pThis);
        pThis->m_hWnd = hWnd;
    } else {
        pThis = (MainWindow*)GetWindowLongPtrW(hWnd, GWLP_USERDATA);
    }

    if (pThis) {
        return pThis->HandleMessage(hWnd, uMsg, wParam, lParam);
    }
    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

void MainWindow::OpenFile(const std::wstring& filePath) {
    LogDebug(L"[MainWindow::OpenFile] start: %s", filePath.c_str());
    if (filePath.empty()) return;

    if (m_fileList.ScanDirectory(filePath)) {
        LogDebug(L"[MainWindow::OpenFile] ScanDirectory OK, total=%d, currentIdx=%d", 
            (int)m_fileList.GetCount(), m_fileList.GetCurrentIndex());
        LoadCurrentFile();
    } else {
        LogDebug(L"[MainWindow::OpenFile] ScanDirectory FAILED!");
    }
}

void MainWindow::NavigateNext() {
    m_fileList.GetNextPath();
    LoadCurrentFile();
}

void MainWindow::NavigatePrev() {
    m_fileList.GetPrevPath();
    LoadCurrentFile();
}

void MainWindow::ReloadCurrentImage() {
    LoadCurrentFile();
    if (m_hWnd) {
        InvalidateRect(m_hWnd, nullptr, FALSE);
    }
}

void MainWindow::LoadCurrentFile() {
    std::wstring path = m_fileList.GetCurrentPath();
    LogDebug(L"[MainWindow::LoadCurrentFile] start: %s", path.c_str());
    if (path.empty()) return;

    if (m_animTimerId) {
        KillTimer(m_hWnd, m_animTimerId);
        m_animTimerId = 0;
    }

    m_currentImage = ImageEngine::Instance().LoadImageFile(path);
    LogDebug(L"[MainWindow::LoadCurrentFile] LoadImageFile done. m_currentImage=%p", m_currentImage.get());

    // 회전/반전 초기화
    m_rotationAngle = 0;
    m_flipH = false;
    m_flipV = false;

    // EXIF 메타데이터 로드 (Tab 키 오버레이용)
    ExifManager::Instance().LoadExif(path, m_currentExif);

    // 열려있는 EXIF 메타데이터 대화상자 내용 실시간 동기화
    if (ExifDialog::IsOpen()) {
        ExifDialog::UpdatePath(path);
    }

    // 앞뒤 이미지 백그라운드 비동기 프리페칭 요청 (0ms 전환 극대화)
    auto prefetchPaths = m_fileList.GetAdjacentPaths(2);
    ImageEngine::Instance().RequestPrefetch(prefetchPaths);

    RecalculateLayout();

    // 타이틀바 갱신
    wchar_t title[512];
    LPCWSTR fName = PathFindFileNameW(path.c_str());
    if (m_currentImage) {
        if (m_currentImage->isIconMultiFrame) {
            swprintf_s(title, L"%s - 아이콘 멀티 규격 (총 %d개 해상도) - EasyPic [ %d / %d ]",
                fName, (int)m_currentImage->frames.size(),
                m_fileList.GetCurrentIndex() + 1, (int)m_fileList.GetCount());
        } else {
            swprintf_s(title, L"%s - %u x %u - EasyPic [ %d / %d ]",
                fName, m_currentImage->totalWidth, m_currentImage->totalHeight,
                m_fileList.GetCurrentIndex() + 1, (int)m_fileList.GetCount());
        }

        // GIF 애니메이션 타이머 설정
        if (m_currentImage->isAnimated && m_currentImage->frames.size() > 1) {
            UINT delay = m_currentImage->frames[0].delayMs;
            if (delay < 20) delay = 100;
            m_animTimerId = SetTimer(m_hWnd, 1001, delay, nullptr);
        }
    } else {
        swprintf_s(title, L"%s - 불러오기 실패 - EasyPic", fName);
    }
    SetWindowTextW(m_hWnd, title);

    InvalidateRect(m_hWnd, nullptr, FALSE);
}

void MainWindow::RecalculateLayout() {
    if (!m_currentImage || m_currentImage->frames.empty()) return;

    RECT rc;
    GetClientRect(m_hWnd, &rc);
    int clientW = rc.right - rc.left;
    int clientH = rc.bottom - rc.top;
    if (clientW <= 0 || clientH <= 0) return;

    if (m_currentImage->isIconMultiFrame) {
        m_zoom = 1.0f;
        m_fitZoom = 1.0f;
        m_offsetX = 0;
        m_offsetY = 0;
        return;
    }

    UINT imgW = m_currentImage->totalWidth;
    UINT imgH = m_currentImage->totalHeight;
    if (m_rotationAngle == 90 || m_rotationAngle == 270) {
        std::swap(imgW, imgH);
    }

    float scaleX = (float)clientW / (float)imgW;
    float scaleY = (float)clientH / (float)imgH;
    m_fitZoom = std::min(scaleX, scaleY);

    switch (m_viewMode) {
    case ViewMode::FitWindow:
        // 창보다 큰 이미지는 비율 유지 축소, 작은 이미지는 100% 원본 크기(1:1)로 중앙 표시
        m_zoom = std::min(1.0f, m_fitZoom);
        break;
    case ViewMode::FitWindowAlways:
        // 무조건 창 크기에 맞추어 확대 또는 축소 (비율 유지)
        m_zoom = m_fitZoom;
        break;
    case ViewMode::ActualSize:
        m_zoom = 1.0f;
        break;
    case ViewMode::FitWidth:
        m_zoom = scaleX;
        break;
    case ViewMode::FitHeight:
        m_zoom = scaleY;
        break;
    }

    // 중앙 정렬 오프셋
    int scaledW = (int)(imgW * m_zoom);
    int scaledH = (int)(imgH * m_zoom);
    m_offsetX = (clientW - scaledW) / 2;
    m_offsetY = (clientH - scaledH) / 2;
}

void MainWindow::SetViewMode(ViewMode mode) {
    m_viewMode = mode;
    RecalculateLayout();
    InvalidateRect(m_hWnd, nullptr, FALSE);
}

void MainWindow::ToggleFullscreen() {
    if (!m_isFullscreen) {
        m_prevStyle = GetWindowLongW(m_hWnd, GWL_STYLE);
        GetWindowPlacement(m_hWnd, &m_prevPlacement);

        HMONITOR hMon = MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi = { sizeof(MONITORINFO) };
        GetMonitorInfoW(hMon, &mi);

        SetWindowLongW(m_hWnd, GWL_STYLE, m_prevStyle & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(m_hWnd, HWND_TOP,
            mi.rcMonitor.left, mi.rcMonitor.top,
            mi.rcMonitor.right - mi.rcMonitor.left,
            mi.rcMonitor.bottom - mi.rcMonitor.top,
            SWP_NOOWNERZORDER | SWP_FRAMECHANGED);

        m_isFullscreen = true;
    } else {
        SetWindowLongW(m_hWnd, GWL_STYLE, m_prevStyle);
        SetWindowPlacement(m_hWnd, &m_prevPlacement);
        SetWindowPos(m_hWnd, nullptr, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);

        m_isFullscreen = false;
    }
    RecalculateLayout();
    InvalidateRect(m_hWnd, nullptr, FALSE);
}

void MainWindow::ZoomAt(float newZoom, int mouseX, int mouseY) {
    if (newZoom < 0.05f) newZoom = 0.05f;
    if (newZoom > 30.0f) newZoom = 30.0f;

    // 마우스 커서 위치를 중심으로 줌 확대/축소
    float imgX = (float)(mouseX - m_offsetX) / m_zoom;
    float imgY = (float)(mouseY - m_offsetY) / m_zoom;

    m_zoom = newZoom;

    m_offsetX = mouseX - (int)(imgX * m_zoom);
    m_offsetY = mouseY - (int)(imgY * m_zoom);

    InvalidateRect(m_hWnd, nullptr, FALSE);
}

void MainWindow::RotateCW() {
    m_rotationAngle = (m_rotationAngle + 90) % 360;
    RecalculateLayout();
    InvalidateRect(m_hWnd, nullptr, FALSE);
}

void MainWindow::RotateCCW() {
    m_rotationAngle = (m_rotationAngle + 270) % 360;
    RecalculateLayout();
    InvalidateRect(m_hWnd, nullptr, FALSE);
}

void MainWindow::FlipH() {
    m_flipH = !m_flipH;
    InvalidateRect(m_hWnd, nullptr, FALSE);
}

void MainWindow::FlipV() {
    m_flipV = !m_flipV;
    InvalidateRect(m_hWnd, nullptr, FALSE);
}

void MainWindow::CopyToClipboard() {
    if (!m_currentImage || m_currentImage->frames.empty()) return;
    HBITMAP hSrc = m_currentImage->frames[m_currentImage->currentFrame].hBitmap;
    if (!hSrc) return;

    if (OpenClipboard(m_hWnd)) {
        EmptyClipboard();
        // 비트맵 복제
        HDC hdcScreen = GetDC(nullptr);
        HDC hdcSrc = CreateCompatibleDC(hdcScreen);
        HDC hdcDst = CreateCompatibleDC(hdcScreen);

        BITMAP bm;
        GetObjectW(hSrc, sizeof(bm), &bm);
        HBITMAP hDst = CreateCompatibleBitmap(hdcScreen, bm.bmWidth, bm.bmHeight);

        HGDIOBJ oldSrc = SelectObject(hdcSrc, hSrc);
        HGDIOBJ oldDst = SelectObject(hdcDst, hDst);

        BitBlt(hdcDst, 0, 0, bm.bmWidth, bm.bmHeight, hdcSrc, 0, 0, SRCCOPY);

        SelectObject(hdcSrc, oldSrc);
        SelectObject(hdcDst, oldDst);
        DeleteDC(hdcSrc);
        DeleteDC(hdcDst);
        ReleaseDC(nullptr, hdcScreen);

        SetClipboardData(CF_BITMAP, hDst);
        CloseClipboard();

        MessageBoxW(m_hWnd, L"이미지가 클립보드에 복사되었습니다.", L"복사 완료", MB_OK | MB_ICONINFORMATION);
    }
}

LRESULT MainWindow::HandleMessage(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        OnPaint(hdc);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1; // 깜빡임 차단

    case WM_SIZE: {
        if (!m_inSizeMove) {
            RecalculateLayout();
            InvalidateRect(hWnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_ENTERSIZEMOVE:
        m_inSizeMove = true;
        return 0;
    case WM_EXITSIZEMOVE:
        m_inSizeMove = false;
        RecalculateLayout();
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0;

    case WM_TIMER: {
        if (wParam == 1001 && m_currentImage && m_currentImage->isAnimated) {
            m_currentImage->currentFrame = (m_currentImage->currentFrame + 1) % (int)m_currentImage->frames.size();
            UINT nextDelay = m_currentImage->frames[m_currentImage->currentFrame].delayMs;
            if (nextDelay < 20) nextDelay = 100;
            SetTimer(hWnd, 1001, nextDelay, nullptr);
            InvalidateRect(hWnd, nullptr, FALSE);
        }
        return 0;
    }

    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        ScreenToClient(hWnd, &pt);

        bool ctrlDown = (GetKeyState(VK_CONTROL) & 0x8000) != 0;

        if (ctrlDown || m_config.wheelAction == WheelAction::Zoom) {
            float factor = (delta > 0) ? 1.15f : (1.0f / 1.15f);
            ZoomAt(m_zoom * factor, pt.x, pt.y);
        } else {
            // 이미지 넘기기
            if (delta < 0) {
                m_fileList.GetNextPath();
                LoadCurrentFile();
            } else {
                m_fileList.GetPrevPath();
                LoadCurrentFile();
            }
        }
        return 0;
    }

    case WM_LBUTTONDOWN: {
        int curX = GET_X_LPARAM(lParam);
        int curY = GET_Y_LPARAM(lParam);
        POINT pt = { curX, curY };

        // 1. 상단 툴바 버튼 클릭 검사
        if (m_showTopToolbar) {
            if (PtInRect(&m_rcBtnFit, pt)) {
                SetViewMode(ViewMode::FitWindow);
                return 0;
            } else if (PtInRect(&m_rcBtn100, pt)) {
                SetViewMode(ViewMode::ActualSize);
                return 0;
            } else if (PtInRect(&m_rcBtnFitW, pt)) {
                SetViewMode(ViewMode::FitWidth);
                return 0;
            } else if (PtInRect(&m_rcBtnFitH, pt)) {
                SetViewMode(ViewMode::FitHeight);
                return 0;
            } else if (PtInRect(&m_rcBtnFull, pt)) {
                ToggleFullscreen();
                return 0;
            } else if (PtInRect(&m_rcBtnExif, pt)) {
                m_showDetailedExif = !m_showDetailedExif;
                InvalidateRect(hWnd, nullptr, FALSE);
                return 0;
            }
        }

        // 2. 하단 네비게이션 및 트랙바 클릭 검사
        if (m_showBottomNav) {
            if (PtInRect(&m_rcPrevBtn, pt)) {
                NavigatePrev();
                return 0;
            } else if (PtInRect(&m_rcNextBtn, pt)) {
                NavigateNext();
                return 0;
            } else if (PtInRect(&m_rcTrackbar, pt) || PtInRect(&m_rcTrackThumb, pt)) {
                m_isDraggingTrackbar = true;
                SetCapture(hWnd);

                int trackW = m_rcTrackbar.right - m_rcTrackbar.left;
                if (trackW > 0 && m_fileList.GetCount() > 1) {
                    float ratio = (float)(curX - m_rcTrackbar.left) / (float)trackW;
                    ratio = std::clamp(ratio, 0.0f, 1.0f);
                    int newIdx = (int)round(ratio * (m_fileList.GetCount() - 1));
                    if (newIdx != m_fileList.GetCurrentIndex()) {
                        m_fileList.SetCurrentIndex(newIdx);
                        LoadCurrentFile();
                    }
                }
                return 0;
            }
        }

        SetCapture(hWnd);
        m_isDragging = true;
        m_lastMousePos.x = curX;
        m_lastMousePos.y = curY;
        return 0;
    }
    case WM_MOUSEMOVE: {
        int curX = GET_X_LPARAM(lParam);
        int curY = GET_Y_LPARAM(lParam);

        if (!m_mouseTracking) {
            TRACKMOUSEEVENT tme = { sizeof(TRACKMOUSEEVENT), TME_LEAVE, hWnd, 0 };
            TrackMouseEvent(&tme);
            m_mouseTracking = true;
        }

        // 1. 하단 트랙바 드래그 중인 경우
        if (m_isDraggingTrackbar) {
            int trackW = m_rcTrackbar.right - m_rcTrackbar.left;
            if (trackW > 0 && m_fileList.GetCount() > 1) {
                float ratio = (float)(curX - m_rcTrackbar.left) / (float)trackW;
                ratio = std::clamp(ratio, 0.0f, 1.0f);
                int newIdx = (int)round(ratio * (m_fileList.GetCount() - 1));
                if (newIdx != m_fileList.GetCurrentIndex()) {
                    m_fileList.SetCurrentIndex(newIdx);
                    LoadCurrentFile();
                }
            }
            return 0;
        }

        // 2. 이미지 패닝 드래그 중인 경우
        if (m_isDragging) {
            int dx = curX - m_lastMousePos.x;
            int dy = curY - m_lastMousePos.y;
            m_offsetX += dx;
            m_offsetY += dy;
            m_lastMousePos.x = curX;
            m_lastMousePos.y = curY;
            InvalidateRect(hWnd, nullptr, FALSE);
            return 0;
        }

        // 3. 상단 툴바 및 하단 바 호버 검사
        RECT rc;
        GetClientRect(hWnd, &rc);
        int clientH = rc.bottom - rc.top;
        UINT dpi = GetDpiForWindow(hWnd);

        bool oldTop = m_showTopToolbar;
        int oldHoverTop = m_hoverTopBtn;
        bool oldBottom = m_showBottomNav;
        bool oldPrev = m_hoverPrevBtn;
        bool oldNext = m_hoverNextBtn;
        bool oldTrack = m_hoverTrackbar;

        int topLimit = MulDiv(60, dpi, 96);
        m_showTopToolbar = (curY <= topLimit);

        if (m_showTopToolbar) {
            POINT pt = { curX, curY };
            if (PtInRect(&m_rcBtnFit, pt)) m_hoverTopBtn = 1;
            else if (PtInRect(&m_rcBtn100, pt)) m_hoverTopBtn = 2;
            else if (PtInRect(&m_rcBtnFitW, pt)) m_hoverTopBtn = 3;
            else if (PtInRect(&m_rcBtnFitH, pt)) m_hoverTopBtn = 4;
            else if (PtInRect(&m_rcBtnFull, pt)) m_hoverTopBtn = 5;
            else if (PtInRect(&m_rcBtnExif, pt)) m_hoverTopBtn = 6;
            else m_hoverTopBtn = 0;
        } else {
            m_hoverTopBtn = 0;
        }

        int bottomLimit = clientH - MulDiv(75, dpi, 96);
        m_showBottomNav = (curY >= bottomLimit && curY <= clientH);

        if (m_showBottomNav) {
            POINT pt = { curX, curY };
            m_hoverPrevBtn = (PtInRect(&m_rcPrevBtn, pt) != FALSE);
            m_hoverNextBtn = (PtInRect(&m_rcNextBtn, pt) != FALSE);
            m_hoverTrackbar = (PtInRect(&m_rcTrackbar, pt) != FALSE || PtInRect(&m_rcTrackThumb, pt) != FALSE);
        } else {
            m_hoverPrevBtn = false;
            m_hoverNextBtn = false;
            m_hoverTrackbar = false;
        }

        if (oldTop != m_showTopToolbar || oldHoverTop != m_hoverTopBtn ||
            oldBottom != m_showBottomNav || oldPrev != m_hoverPrevBtn || 
            oldNext != m_hoverNextBtn || oldTrack != m_hoverTrackbar) {
            InvalidateRect(hWnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        if (m_isDraggingTrackbar) {
            ReleaseCapture();
            m_isDraggingTrackbar = false;
            InvalidateRect(hWnd, nullptr, FALSE);
        }
        if (m_isDragging) {
            ReleaseCapture();
            m_isDragging = false;
        }
        return 0;
    }
    case WM_MOUSELEAVE: {
        m_mouseTracking = false;
        if (m_showTopToolbar || m_hoverTopBtn != 0 || m_showBottomNav || m_hoverPrevBtn || m_hoverNextBtn || m_hoverTrackbar) {
            m_showTopToolbar = false;
            m_hoverTopBtn = 0;
            m_showBottomNav = false;
            m_hoverPrevBtn = false;
            m_hoverNextBtn = false;
            m_hoverTrackbar = false;
            InvalidateRect(hWnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        // 더블클릭 최대화 기능 완전 제거 (네비게이션 연타 시 최대화 오작동 방지)
        int curX = GET_X_LPARAM(lParam);
        int curY = GET_Y_LPARAM(lParam);
        if (m_showBottomNav) {
            POINT pt = { curX, curY };
            if (PtInRect(&m_rcPrevBtn, pt)) {
                NavigatePrev();
                return 0;
            } else if (PtInRect(&m_rcNextBtn, pt)) {
                NavigateNext();
                return 0;
            }
        }
        return 0;
    }

    case WM_RBUTTONUP: {
        POINT pt;
        GetCursorPos(&pt);
        UINT dpi = GetDpiForWindow(hWnd);

        HMENU hMenu = MenuHelper::CreateImageContextMenu(dpi);

        // 현재 뷰 모드 체크 표시
        UINT curViewCmd = IDM_VIEW_FIT;
        if (m_viewMode == ViewMode::ActualSize) curViewCmd = IDM_VIEW_100;
        else if (m_viewMode == ViewMode::FitWidth) curViewCmd = IDM_VIEW_FIT_WIDTH;
        else if (m_viewMode == ViewMode::FitHeight) curViewCmd = IDM_VIEW_FIT_HEIGHT;

        CheckMenuRadioItem(hMenu, IDM_VIEW_FIT, IDM_VIEW_FIT_HEIGHT, curViewCmd, MF_BYCOMMAND);

        SetForegroundWindow(hWnd);
        TrackPopupMenuEx(hMenu, TPM_RIGHTBUTTON, pt.x, pt.y, hWnd, nullptr);
        MenuHelper::DestroyMenuBitmaps(hMenu);
        DestroyMenu(hMenu);
        return 0;
    }

    case WM_COMMAND: {
        WORD id = LOWORD(wParam);
        switch (id) {
        case IDM_PREV_IMAGE:
            m_fileList.GetPrevPath();
            LoadCurrentFile();
            break;
        case IDM_NEXT_IMAGE:
            m_fileList.GetNextPath();
            LoadCurrentFile();
            break;
        case IDM_FIRST_IMAGE:
            m_fileList.GetFirstPath();
            LoadCurrentFile();
            break;
        case IDM_LAST_IMAGE:
            m_fileList.GetLastPath();
            LoadCurrentFile();
            break;
        case IDM_VIEW_FIT:
            SetViewMode(ViewMode::FitWindow);
            break;
        case IDM_VIEW_FIT_ALWAYS:
            SetViewMode(ViewMode::FitWindowAlways);
            break;
        case IDM_VIEW_100:
            SetViewMode(ViewMode::ActualSize);
            break;
        case IDM_VIEW_FIT_WIDTH:
            SetViewMode(ViewMode::FitWidth);
            break;
        case IDM_VIEW_FIT_HEIGHT:
            SetViewMode(ViewMode::FitHeight);
            break;
        case IDM_VIEW_FULLSCREEN:
            ToggleFullscreen();
            break;
        case IDM_ROTATE_CW:
            RotateCW();
            break;
        case IDM_ROTATE_CCW:
            RotateCCW();
            break;
        case IDM_FLIP_H:
            FlipH();
            break;
        case IDM_FLIP_V:
            FlipV();
            break;
        case IDM_IMAGE_EDIT: {
            std::wstring cur = m_fileList.GetCurrentPath();
            ImageBatchDialog::Show(hWnd, cur);
            break;
        }
        case IDM_EXIF_VIEW: {
            std::wstring cur = m_fileList.GetCurrentPath();
            if (!cur.empty()) {
                ExifDialog::Show(hWnd, cur);
                // 메타데이터 수정 가능성이 있으므로 파일 다시 로드
                LoadCurrentFile();
            }
            break;
        }
        case IDM_FILE_OPEN: {
            wchar_t szFile[MAX_PATH] = { 0 };
            OPENFILENAMEW ofn = { sizeof(OPENFILENAMEW) };
            ofn.hwndOwner = hWnd;
            ofn.lpstrFilter = L"모든 이미지 파일\0*.jpg;*.jpeg;*.png;*.gif;*.bmp;*.webp;*.ico;*.tiff;*.tif\0모든 파일 (*.*)\0*.*\0";
            ofn.lpstrFile = szFile;
            ofn.nMaxFile = MAX_PATH;
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
            if (GetOpenFileNameW(&ofn)) {
                OpenFile(szFile);
            }
            break;
        }
        case IDM_FILE_COPY:
            CopyToClipboard();
            break;
        case IDM_FILE_DELETE: {
            std::wstring nextToLoad;
            if (m_fileList.DeleteCurrentFile(hWnd, nextToLoad)) {
                if (!nextToLoad.empty()) {
                    LoadCurrentFile();
                } else {
                    m_currentImage.reset();
                    SetWindowTextW(hWnd, L"EasyPic - 이미지가 없습니다.");
                    InvalidateRect(hWnd, nullptr, TRUE);
                }
            }
            break;
        }
        case IDM_SETTINGS: {
            AppConfig oldConfig = m_config;
            if (SettingsDialog::Show(hWnd, m_config) == IDOK) {
                if (oldConfig.defaultViewMode != m_config.defaultViewMode) {
                    SetViewMode(m_config.defaultViewMode);
                }
                if (oldConfig.autoRotateExif != m_config.autoRotateExif) {
                    ImageEngine::Instance().SetAutoRotate(m_config.autoRotateExif);
                    ImageEngine::Instance().ClearCache();
                    LoadCurrentFile();
                }
                InvalidateRect(hWnd, nullptr, FALSE);
            }
            break;
        }
        case IDM_EXIT:
            DestroyWindow(hWnd);
            break;
        }
        return 0;
    }

    case WM_KEYDOWN: {
        switch (wParam) {
        case VK_LEFT:
        case VK_PRIOR: // PageUp
        case VK_BACK:
            m_fileList.GetPrevPath();
            LoadCurrentFile();
            break;
        case VK_RIGHT:
        case VK_NEXT: // PageDown
        case VK_SPACE:
            m_fileList.GetNextPath();
            LoadCurrentFile();
            break;
        case VK_HOME:
            m_fileList.GetFirstPath();
            LoadCurrentFile();
            break;
        case VK_END:
            m_fileList.GetLastPath();
            LoadCurrentFile();
            break;
        case '1':
            SetViewMode(ViewMode::FitWindow);
            break;
        case '2':
            SetViewMode(ViewMode::ActualSize);
            break;
        case '3':
            SetViewMode(ViewMode::FitWidth);
            break;
        case '4':
            SetViewMode(ViewMode::FitHeight);
            break;
        case '5':
            SetViewMode(ViewMode::FitWindowAlways);
            break;
        case VK_TAB:
            m_showDetailedExif = !m_showDetailedExif;
            InvalidateRect(hWnd, nullptr, FALSE);
            break;
        case VK_F11:
            ToggleFullscreen();
            break;
        case VK_ESCAPE:
            if (m_isFullscreen) {
                ToggleFullscreen();
            } else {
                DestroyWindow(hWnd);
            }
            break;
        case 'T':
        case 'I': {
            std::wstring cur = m_fileList.GetCurrentPath();
            if (!cur.empty()) {
                ExifDialog::Show(hWnd, cur);
            }
            break;
        }
        case 'E': {
            std::wstring cur = m_fileList.GetCurrentPath();
            ImageBatchDialog::Show(hWnd, cur);
            break;
        }
        case 'O':
            if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
                SendMessageW(hWnd, WM_COMMAND, IDM_FILE_OPEN, 0);
            } else {
                m_config.showOverlayInfo = !m_config.showOverlayInfo;
                SettingsDialog::SaveConfigToRegistry(m_config);
                InvalidateRect(hWnd, nullptr, FALSE);
            }
            break;
        case 'C':
            if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
                CopyToClipboard();
            }
            break;
        case 'R':
            if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
                RotateCW();
            }
            break;
        case 'L':
            if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
                RotateCCW();
            }
            break;
        case 'H':
            if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
                FlipH();
            }
            break;
        case 'V':
            if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
                FlipV();
            }
            break;
        case VK_DELETE:
            SendMessageW(hWnd, WM_COMMAND, IDM_FILE_DELETE, 0);
            break;
        case VK_OEM_PLUS:
        case VK_ADD: {
            RECT rc;
            GetClientRect(hWnd, &rc);
            ZoomAt(m_zoom * 1.2f, (rc.right - rc.left) / 2, (rc.bottom - rc.top) / 2);
            break;
        }
        case VK_OEM_MINUS:
        case VK_SUBTRACT: {
            RECT rc;
            GetClientRect(hWnd, &rc);
            ZoomAt(m_zoom / 1.2f, (rc.right - rc.left) / 2, (rc.bottom - rc.top) / 2);
            break;
        }
        }
        return 0;
    }

    case WM_DROPFILES: {
        HDROP hDrop = (HDROP)wParam;
        wchar_t szFile[MAX_PATH] = { 0 };
        if (DragQueryFileW(hDrop, 0, szFile, MAX_PATH)) {
            OpenFile(szFile);
        }
        DragFinish(hDrop);
        return 0;
    }

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

// 8x8 화이트/연회색 그래픽 툴 표준 체커보드 패턴 브러시 (투명 배경 표현)
static HBRUSH GetCheckerboardBrush() {
    static HBRUSH s_hBrush = nullptr;
    if (!s_hBrush) {
        const int cellSize = 8;
        const int bmpSize = cellSize * 2; // 16x16
        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = bmpSize;
        bmi.bmiHeader.biHeight = bmpSize;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        uint32_t pixels[16 * 16];
        uint32_t c1 = 0xFFFFFFFF; // 흰색 (255, 255, 255)
        uint32_t c2 = 0xFFE4E4E4; // 연회색 (228, 228, 228)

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

void MainWindow::OnPaint(HDC hdc) {
    RECT rc;
    GetClientRect(m_hWnd, &rc);
    int clientW = rc.right - rc.left;
    int clientH = rc.bottom - rc.top;
    if (clientW <= 0 || clientH <= 0) return;

    // 더블 버퍼링용 메모리 DC 생성
    HDC hdcMem = CreateCompatibleDC(hdc);
    HBITMAP hbmMem = CreateCompatibleBitmap(hdc, clientW, clientH);
    HGDIOBJ oldBmMem = SelectObject(hdcMem, hbmMem);

    // 배경 채우기
    COLORREF bgClr = RGB(36, 36, 36);
    if (m_config.bgTheme == BgTheme::DeepBlack) bgClr = RGB(0, 0, 0);
    else if (m_config.bgTheme == BgTheme::LightGray) bgClr = RGB(225, 225, 225);

    HBRUSH hbrBg = CreateSolidBrush(bgClr);
    FillRect(hdcMem, &rc, hbrBg);
    DeleteObject(hbrBg);

    // 이미지 그리기
    if (m_currentImage && !m_currentImage->frames.empty()) {
        if (m_currentImage->isIconMultiFrame) {
            RenderIconGrid(hdcMem, rc);
        } else {
            const auto& curFrame = m_currentImage->frames[m_currentImage->currentFrame];
            if (curFrame.hBitmap) {
                HDC hdcSrc = CreateCompatibleDC(hdc);
                HGDIOBJ oldSrcBm = SelectObject(hdcSrc, curFrame.hBitmap);

                SetStretchBltMode(hdcMem, HALFTONE);
                SetBrushOrgEx(hdcMem, 0, 0, nullptr);

                int srcW = curFrame.width;
                int srcH = curFrame.height;
                int dstW = (int)(srcW * m_zoom);
                int dstH = (int)(srcH * m_zoom);

                if (m_rotationAngle == 90 || m_rotationAngle == 270) {
                    dstW = (int)(srcH * m_zoom);
                    dstH = (int)(srcW * m_zoom);
                }

                // 투명 알파 채널 유무에 따른 렌더링 분기
                if (curFrame.hasAlpha) {
                    RECT rcImg = { m_offsetX, m_offsetY, m_offsetX + dstW, m_offsetY + dstH };

                    if (m_rotationAngle == 0 && !m_flipH && !m_flipV) {
                        // 체커보드 패턴 채우기 (패닝과 일치하도록 브러시 원점 설정)
                        int orgX = (m_offsetX % 16 + 16) % 16;
                        int orgY = (m_offsetY % 16 + 16) % 16;
                        SetBrushOrgEx(hdcMem, orgX, orgY, nullptr);
                        FillRect(hdcMem, &rcImg, GetCheckerboardBrush());

                        BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
                        GdiAlphaBlend(hdcMem, m_offsetX, m_offsetY, dstW, dstH,
                            hdcSrc, 0, 0, srcW, srcH, bf);
                    } else {
                        int orgX = (m_offsetX % 16 + 16) % 16;
                        int orgY = (m_offsetY % 16 + 16) % 16;
                        SetBrushOrgEx(hdcMem, orgX, orgY, nullptr);
                        FillRect(hdcMem, &rcImg, GetCheckerboardBrush());

                        HDC hdcTemp = CreateCompatibleDC(hdc);
                        HBITMAP hbmTemp = CreateCompatibleBitmap(hdc, srcW, srcH);
                        HGDIOBJ oldTempBm = SelectObject(hdcTemp, hbmTemp);

                        RECT rcSrcTemp = { 0, 0, srcW, srcH };
                        SetBrushOrgEx(hdcTemp, 0, 0, nullptr);
                        FillRect(hdcTemp, &rcSrcTemp, GetCheckerboardBrush());

                        BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
                        GdiAlphaBlend(hdcTemp, 0, 0, srcW, srcH, hdcSrc, 0, 0, srcW, srcH, bf);

                        POINT pts[3];
                        int left = m_offsetX;
                        int top = m_offsetY;
                        int right = m_offsetX + dstW;
                        int bottom = m_offsetY + dstH;

                        if (m_flipH) std::swap(left, right);
                        if (m_flipV) std::swap(top, bottom);

                        switch (m_rotationAngle) {
                        case 0:
                            pts[0] = { left, top };
                            pts[1] = { right, top };
                            pts[2] = { left, bottom };
                            break;
                        case 90:
                            pts[0] = { right, top };
                            pts[1] = { right, bottom };
                            pts[2] = { left, top };
                            break;
                        case 180:
                            pts[0] = { right, bottom };
                            pts[1] = { left, bottom };
                            pts[2] = { right, top };
                            break;
                        case 270:
                            pts[0] = { left, bottom };
                            pts[1] = { left, top };
                            pts[2] = { right, bottom };
                            break;
                        }

                        PlgBlt(hdcMem, pts, hdcTemp, 0, 0, srcW, srcH, nullptr, 0, 0);

                        SelectObject(hdcTemp, oldTempBm);
                        DeleteObject(hbmTemp);
                        DeleteDC(hdcTemp);
                    }
                } else {
                    // 알파 없는 일반 이미지 고속 렌더링
                    if (m_rotationAngle == 0 && !m_flipH && !m_flipV) {
                        StretchBlt(hdcMem, m_offsetX, m_offsetY, dstW, dstH,
                            hdcSrc, 0, 0, srcW, srcH, SRCCOPY);
                    } else {
                        POINT pts[3]; // TopLeft, TopRight, BottomLeft
                        int left = m_offsetX;
                        int top = m_offsetY;
                        int right = m_offsetX + dstW;
                        int bottom = m_offsetY + dstH;

                        if (m_flipH) std::swap(left, right);
                        if (m_flipV) std::swap(top, bottom);

                        switch (m_rotationAngle) {
                        case 0:
                            pts[0] = { left, top };
                            pts[1] = { right, top };
                            pts[2] = { left, bottom };
                            break;
                        case 90:
                            pts[0] = { right, top };
                            pts[1] = { right, bottom };
                            pts[2] = { left, top };
                            break;
                        case 180:
                            pts[0] = { right, bottom };
                            pts[1] = { left, bottom };
                            pts[2] = { right, top };
                            break;
                        case 270:
                            pts[0] = { left, bottom };
                            pts[1] = { left, top };
                            pts[2] = { right, bottom };
                            break;
                        }

                        PlgBlt(hdcMem, pts, hdcSrc, 0, 0, srcW, srcH, nullptr, 0, 0);
                    }
                }

                SelectObject(hdcSrc, oldSrcBm);
                DeleteDC(hdcSrc);
            }
        }
    } else {
        // 이미지가 없을 때 안내 문구
        SetBkMode(hdcMem, TRANSPARENT);
        SetTextColor(hdcMem, RGB(180, 180, 180));
        HFONT hFont = CreateFontW(-18, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"맑은 고딕");
        HGDIOBJ oldFont = SelectObject(hdcMem, hFont);
        RECT rcText = rc;
        DrawTextW(hdcMem, L"열려있는 이미지가 없습니다.\n\n이미지 파일을 창 안으로 드래그 앤 드롭하거나\n우클릭 메뉴에서 [열기]를 선택하세요.", -1, &rcText, DT_CENTER | DT_VCENTER);
        SelectObject(hdcMem, oldFont);
        DeleteObject(hFont);
    }

    // 좌측 상단 정보 오버레이 렌더링 (상단 툴바가 떠있을 때는 오버레이와 겹치지 않게 숨김)
    if (!m_showTopToolbar) {
        DrawTopLeftInfo(hdcMem, rc);
    }

    // 상단 마우스 호버 컨트롤 툴바 렌더링 (정보 및 표시 방식 조정)
    DrawTopToolbar(hdcMem, rc);

    // 하단 마우스 호버 네비게이션 바 렌더링
    DrawBottomNavBar(hdcMem, rc);

    // 화면 복사
    BitBlt(hdc, 0, 0, clientW, clientH, hdcMem, 0, 0, SRCCOPY);

    SelectObject(hdcMem, oldBmMem);
    DeleteObject(hbmMem);
    DeleteDC(hdcMem);
}

void MainWindow::RenderIconGrid(HDC hdcMem, const RECT& rcClient) {
    if (!m_currentImage || m_currentImage->frames.empty()) return;

    UINT dpi = GetDpiForWindow(m_hWnd);
    int clientW = rcClient.right - rcClient.left;
    int clientH = rcClient.bottom - rcClient.top;

    struct CardInfo {
        int frameIdx;
        int imgW;
        int imgH;
        int cardW;
        int cardH;
    };

    int cardPad = MulDiv(10, dpi, 96);
    int labelH = MulDiv(18, dpi, 96);
    int gap = MulDiv(14, dpi, 96);

    std::vector<CardInfo> cards;
    cards.reserve(m_currentImage->frames.size());

    for (size_t i = 0; i < m_currentImage->frames.size(); ++i) {
        const auto& f = m_currentImage->frames[i];
        if (!f.hBitmap || f.width == 0 || f.height == 0) continue;

        CardInfo c;
        c.frameIdx = (int)i;
        c.imgW = f.width;
        c.imgH = f.height;
        c.cardW = (std::max)(c.imgW + cardPad * 2, (int)MulDiv(64, dpi, 96));
        c.cardH = c.imgH + labelH + cardPad * 2;
        cards.push_back(c);
    }

    if (cards.empty()) return;

    // 플로우 레이아웃 계산: 가로폭에 맞춰 배치 후 넘어가면 다음 줄
    int maxRowW = (std::max)(clientW - MulDiv(80, dpi, 96), (int)MulDiv(300, dpi, 96));

    struct RowInfo {
        std::vector<int> cardIndices;
        int rowW = 0;
        int rowH = 0;
    };

    std::vector<RowInfo> rows;
    RowInfo curRow;
    int curRowW = 0;

    for (size_t i = 0; i < cards.size(); ++i) {
        int itemW = cards[i].cardW;
        int neededW = curRow.cardIndices.empty() ? itemW : (curRowW + gap + itemW);

        if (!curRow.cardIndices.empty() && neededW > maxRowW) {
            rows.push_back(curRow);
            curRow = RowInfo();
            curRowW = 0;
        }

        curRow.cardIndices.push_back((int)i);
        curRowW = curRow.cardIndices.empty() ? itemW : (curRowW + (curRow.cardIndices.size() > 1 ? gap : 0) + itemW);
        curRow.rowW = curRowW;
        curRow.rowH = (std::max)(curRow.rowH, cards[i].cardH);
    }
    if (!curRow.cardIndices.empty()) {
        rows.push_back(curRow);
    }

    // 전체 바운딩 높이 계산
    int totalGridH = 0;
    for (size_t r = 0; r < rows.size(); ++r) {
        totalGridH += rows[r].rowH;
        if (r > 0) totalGridH += gap;
    }

    // 화면 중앙 정렬 시작 좌표
    int startY = (clientH - totalGridH) / 2 + m_offsetY;
    if (startY < MulDiv(55, dpi, 96)) startY = MulDiv(55, dpi, 96) + m_offsetY;

    // 폰트 생성
    HFONT hFontLbl = CreateFontW(-MulDiv(11, dpi, 96), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"맑은 고딕");
    HGDIOBJ oldFont = SelectObject(hdcMem, hFontLbl);

    int curY = startY;
    for (const auto& row : rows) {
        int startX = (clientW - row.rowW) / 2 + m_offsetX;
        int curX = startX;

        for (int cIdx : row.cardIndices) {
            const auto& c = cards[cIdx];
            const auto& f = m_currentImage->frames[c.frameIdx];

            int cardX = curX;
            // 각 카드는 해당 행의 최대 높이(row.rowH) 기준으로 수직 중앙 정렬
            int cardY = curY + (row.rowH - c.cardH) / 2;

            RECT rcCard = { cardX, cardY, cardX + c.cardW, cardY + c.cardH };

            // 1. 카드 배경 (다크 둥근 사각형)
            HBRUSH hbrCard = CreateSolidBrush(RGB(28, 28, 28));
            HPEN hPenCard = CreatePen(PS_SOLID, 1, RGB(55, 55, 55));
            HGDIOBJ oldBr = SelectObject(hdcMem, hbrCard);
            HGDIOBJ oldPen = SelectObject(hdcMem, hPenCard);
            RoundRect(hdcMem, rcCard.left, rcCard.top, rcCard.right, rcCard.bottom, MulDiv(8, dpi, 96), MulDiv(8, dpi, 96));
            SelectObject(hdcMem, oldPen);
            SelectObject(hdcMem, oldBr);
            DeleteObject(hPenCard);
            DeleteObject(hbrCard);

            // 2. 아이콘 영역 렌더링
            int imgDstX = cardX + (c.cardW - c.imgW) / 2;
            int imgDstY = cardY + cardPad;
            RECT rcIcon = { imgDstX, imgDstY, imgDstX + c.imgW, imgDstY + c.imgH };

            // 체커보드 배경 깔기
            FillRect(hdcMem, &rcIcon, GetCheckerboardBrush());

            // 비트맵 복사
            HDC hdcSrc = CreateCompatibleDC(hdcMem);
            HGDIOBJ oldSrcBm = SelectObject(hdcSrc, f.hBitmap);

            if (f.hasAlpha) {
                BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
                GdiAlphaBlend(hdcMem, imgDstX, imgDstY, c.imgW, c.imgH,
                    hdcSrc, 0, 0, c.imgW, c.imgH, bf);
            } else {
                BitBlt(hdcMem, imgDstX, imgDstY, c.imgW, c.imgH,
                    hdcSrc, 0, 0, SRCCOPY);
            }

            SelectObject(hdcSrc, oldSrcBm);
            DeleteDC(hdcSrc);

            // 3. 하단 라벨 렌더링
            RECT rcLbl = { cardX + MulDiv(4, dpi, 96), cardY + c.cardH - labelH - MulDiv(4, dpi, 96),
                           cardX + c.cardW - MulDiv(4, dpi, 96), cardY + c.cardH - MulDiv(4, dpi, 96) };

            HBRUSH hbrPill = CreateSolidBrush(RGB(40, 40, 40));
            HPEN hPenPill = CreatePen(PS_SOLID, 1, RGB(65, 65, 65));
            SelectObject(hdcMem, hbrPill);
            SelectObject(hdcMem, hPenPill);
            RoundRect(hdcMem, rcLbl.left, rcLbl.top, rcLbl.right, rcLbl.bottom, MulDiv(4, dpi, 96), MulDiv(4, dpi, 96));
            SelectObject(hdcMem, oldPen);
            SelectObject(hdcMem, oldBr);
            DeleteObject(hPenPill);
            DeleteObject(hbrPill);

            wchar_t szDim[64];
            swprintf_s(szDim, L"%u × %u", c.imgW, c.imgH);
            SetBkMode(hdcMem, TRANSPARENT);
            SetTextColor(hdcMem, RGB(225, 225, 225));
            DrawTextW(hdcMem, szDim, -1, &rcLbl, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            curX += c.cardW + gap;
        }

        curY += row.rowH + gap;
    }

    SelectObject(hdcMem, oldFont);
    DeleteObject(hFontLbl);
}

void MainWindow::DrawTopLeftInfo(HDC hdc, const RECT& rcClient) {
    if (!m_config.showOverlayInfo || !m_currentImage) return;

    UINT dpi = GetDpiForWindow(m_hWnd);
    int padX = MulDiv(10, dpi, 96);
    int padY = MulDiv(8, dpi, 96);
    int startX = MulDiv(15, dpi, 96);
    int startY = MulDiv(15, dpi, 96);

    std::wstring path = m_fileList.GetCurrentPath();
    LPCWSTR fName = PathFindFileNameW(path.c_str());

    double sizeMb = (double)m_currentImage->fileSize / (1024.0 * 1024.0);
    int zoomPercent = (int)(m_zoom * 100.0f + 0.5f);

    std::vector<std::wstring> lines;
    wchar_t line1[512];
    if (m_currentImage->isIconMultiFrame) {
        swprintf_s(line1, L"[%d / %d]  %s  |  아이콘 멀티 규격 (총 %d개 해상도 프레임)  |  %.2f MB",
            m_fileList.GetCurrentIndex() + 1, (int)m_fileList.GetCount(),
            fName, (int)m_currentImage->frames.size(), sizeMb);
    } else {
        swprintf_s(line1, L"[%d / %d]  %s  |  %u x %u  |  %d%%  |  %.2f MB",
            m_fileList.GetCurrentIndex() + 1, (int)m_fileList.GetCount(),
            fName, m_currentImage->totalWidth, m_currentImage->totalHeight, zoomPercent, sizeMb);
    }
    lines.push_back(line1);

    if (m_showDetailedExif) {
        if (!m_currentExif.dateTimeOriginal.empty()) {
            lines.push_back(L"촬영 일시: " + m_currentExif.dateTimeOriginal);
        }
        std::wstring camInfo;
        if (!m_currentExif.cameraMake.empty()) camInfo += m_currentExif.cameraMake + L" ";
        if (!m_currentExif.cameraModel.empty()) camInfo += m_currentExif.cameraModel;
        if (!camInfo.empty()) {
            lines.push_back(L"카메라: " + camInfo);
        }
        if (!m_currentExif.lensModel.empty()) {
            lines.push_back(L"렌즈: " + m_currentExif.lensModel);
        }
        std::wstring settings;
        if (!m_currentExif.fNumber.empty()) settings += L"F/" + m_currentExif.fNumber + L"  ";
        if (!m_currentExif.exposureTime.empty()) settings += m_currentExif.exposureTime + L"s  ";
        if (!m_currentExif.isoSpeed.empty()) settings += L"ISO " + m_currentExif.isoSpeed + L"  ";
        if (!m_currentExif.focalLength.empty()) settings += m_currentExif.focalLength + L"mm";
        if (!settings.empty()) {
            lines.push_back(L"촬영 설정: " + settings);
        }
        if (lines.size() == 1) {
            lines.push_back(L"(상세 EXIF 정보 없음)");
        }
        lines.push_back(L"[Tab] 키: 상세 정보 숨김  |  [O] 키: 오버레이 켜기/끄기");
    }

    HFONT hFont = CreateFontW(-MulDiv(13, dpi, 96), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"맑은 고딕");
    HGDIOBJ oldFont = SelectObject(hdc, hFont);

    // 텍스트 전체 영역 계산
    int maxW = 0;
    int lineH = MulDiv(20, dpi, 96);
    for (const auto& l : lines) {
        SIZE sz = { 0 };
        GetTextExtentPoint32W(hdc, l.c_str(), (int)l.length(), &sz);
        if (sz.cx > maxW) maxW = sz.cx;
    }

    int boxW = maxW + padX * 2;
    int boxH = (int)lines.size() * lineH + padY * 2;

    RECT rcBox = { startX, startY, startX + boxW, startY + boxH };

    // 반투명 다크 배경 박스
    HBRUSH hbrBg = CreateSolidBrush(RGB(18, 18, 18));
    HPEN hPen = CreatePen(PS_SOLID, 1, RGB(60, 60, 60));
    HGDIOBJ oldBr = SelectObject(hdc, hbrBg);
    HGDIOBJ oldPen = SelectObject(hdc, hPen);
    RoundRect(hdc, rcBox.left, rcBox.top, rcBox.right, rcBox.bottom, MulDiv(8, dpi, 96), MulDiv(8, dpi, 96));
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(hPen);
    DeleteObject(hbrBg);

    SetBkMode(hdc, TRANSPARENT);
    int curY = startY + padY;
    for (size_t i = 0; i < lines.size(); ++i) {
        RECT rcLine = { startX + padX, curY, startX + boxW - padX, curY + lineH };
        if (i == 0) {
            SetTextColor(hdc, RGB(255, 255, 255));
        } else if (i == lines.size() - 1 && m_showDetailedExif) {
            SetTextColor(hdc, RGB(140, 180, 220));
        } else {
            SetTextColor(hdc, RGB(220, 220, 220));
        }
        DrawTextW(hdc, lines[i].c_str(), -1, &rcLine, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        curY += lineH;
    }

    SelectObject(hdc, oldFont);
    DeleteObject(hFont);
}

void MainWindow::DrawTopToolbar(HDC hdc, const RECT& rcClient) {
    if (!m_showTopToolbar || !m_currentImage) return;

    UINT dpi = GetDpiForWindow(m_hWnd);
    int clientW = rcClient.right - rcClient.left;

    int barH = MulDiv(40, dpi, 96);
    int barY = MulDiv(10, dpi, 96);
    int padX = MulDiv(12, dpi, 96);
    int barW = (std::min)(clientW - padX * 2, MulDiv(880, dpi, 96));
    int barX = (clientW - barW) / 2;

    RECT rcBar = { barX, barY, barX + barW, barY + barH };

    // 반투명 다크 배경 바
    HBRUSH hbrBar = CreateSolidBrush(RGB(24, 24, 24));
    HPEN hPen = CreatePen(PS_SOLID, 1, RGB(70, 70, 70));
    HGDIOBJ oldBr = SelectObject(hdc, hbrBar);
    HGDIOBJ oldPen = SelectObject(hdc, hPen);
    RoundRect(hdc, rcBar.left, rcBar.top, rcBar.right, rcBar.bottom, MulDiv(8, dpi, 96), MulDiv(8, dpi, 96));
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(hPen);
    DeleteObject(hbrBar);

    // 1. 좌측 정보 영역
    std::wstring path = m_fileList.GetCurrentPath();
    LPCWSTR fName = PathFindFileNameW(path.c_str());
    double sizeMb = (double)m_currentImage->fileSize / (1024.0 * 1024.0);
    int zoomPercent = (int)(m_zoom * 100.0f + 0.5f);

    wchar_t szInfo[256];
    if (m_currentImage->isIconMultiFrame) {
        swprintf_s(szInfo, L"%s  |  아이콘 멀티 규격 (총 %d개 해상도 일괄 표시)  |  %.2f MB",
            fName, (int)m_currentImage->frames.size(), sizeMb);
    } else {
        swprintf_s(szInfo, L"%s  |  %u x %u  |  %d%%  |  %.2f MB",
            fName, m_currentImage->totalWidth, m_currentImage->totalHeight, zoomPercent, sizeMb);
    }

    SetBkMode(hdc, TRANSPARENT);
    HFONT hFontInfo = CreateFontW(-MulDiv(12, dpi, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"맑은 고딕");
    HFONT hFontBold = CreateFontW(-MulDiv(12, dpi, 96), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"맑은 고딕");

    HGDIOBJ oldFont = SelectObject(hdc, hFontInfo);

    // [ℹ️ 정보] 버튼
    int btnInfoW = MulDiv(60, dpi, 96);
    int btnH = barH - MulDiv(10, dpi, 96);
    int btnY = barY + MulDiv(5, dpi, 96);
    int curX = barX + MulDiv(8, dpi, 96);

    m_rcBtnExif = { curX, btnY, curX + btnInfoW, btnY + btnH };
    bool hoverExif = (m_hoverTopBtn == 6);
    COLORREF bgExif = m_showDetailedExif ? RGB(45, 125, 230) : (hoverExif ? RGB(55, 55, 55) : RGB(38, 38, 38));
    COLORREF borderExif = m_showDetailedExif ? RGB(90, 160, 255) : (hoverExif ? RGB(90, 90, 90) : RGB(60, 60, 60));
    HBRUSH hbrExif = CreateSolidBrush(bgExif);
    HPEN hPenExif = CreatePen(PS_SOLID, 1, borderExif);
    SelectObject(hdc, hbrExif);
    SelectObject(hdc, hPenExif);
    RoundRect(hdc, m_rcBtnExif.left, m_rcBtnExif.top, m_rcBtnExif.right, m_rcBtnExif.bottom, MulDiv(5, dpi, 96), MulDiv(5, dpi, 96));
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(hPenExif);
    DeleteObject(hbrExif);

    SelectObject(hdc, hFontBold);
    SetTextColor(hdc, RGB(255, 255, 255));
    DrawTextW(hdc, L"ℹ️ 정보", -1, &m_rcBtnExif, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    curX += btnInfoW + MulDiv(8, dpi, 96);

    // 우측 버튼군 너비 계산
    int btnViewW = MulDiv(76, dpi, 96);
    int totalRightBtnsW = (btnViewW + MulDiv(5, dpi, 96)) * 5;
    int rightStartX = barX + barW - totalRightBtnsW - MulDiv(8, dpi, 96);

    // 텍스트 정보 그리기 (curX부터 rightStartX 사이)
    RECT rcText = { curX, barY, rightStartX - MulDiv(8, dpi, 96), barY + barH };
    SelectObject(hdc, hFontInfo);
    SetTextColor(hdc, RGB(225, 225, 225));
    DrawTextW(hdc, szInfo, -1, &rcText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    // 2. 우측 표시 방식 버튼들
    struct ViewBtnDef {
        int id;
        const wchar_t* text;
        bool isActive;
        RECT* pRc;
    };

    ViewBtnDef btns[5] = {
        { 1, L"화면 맞춤", (m_viewMode == ViewMode::FitWindow), &m_rcBtnFit },
        { 2, L"원본 100%", (m_viewMode == ViewMode::ActualSize), &m_rcBtn100 },
        { 3, L"너비 맞춤", (m_viewMode == ViewMode::FitWidth), &m_rcBtnFitW },
        { 4, L"높이 맞춤", (m_viewMode == ViewMode::FitHeight), &m_rcBtnFitH },
        { 5, L"전체 화면", m_isFullscreen, &m_rcBtnFull }
    };

    int bx = rightStartX;
    for (int i = 0; i < 5; ++i) {
        *(btns[i].pRc) = { bx, btnY, bx + btnViewW, btnY + btnH };
        bool isHover = (m_hoverTopBtn == btns[i].id);

        COLORREF bgClr = btns[i].isActive ? RGB(45, 125, 230) : (isHover ? RGB(55, 55, 55) : RGB(38, 38, 38));
        COLORREF borderClr = btns[i].isActive ? RGB(90, 160, 255) : (isHover ? RGB(90, 90, 90) : RGB(60, 60, 60));

        HBRUSH hbrBtn = CreateSolidBrush(bgClr);
        HPEN hPenB = CreatePen(PS_SOLID, 1, borderClr);
        SelectObject(hdc, hbrBtn);
        SelectObject(hdc, hPenB);
        RoundRect(hdc, btns[i].pRc->left, btns[i].pRc->top, btns[i].pRc->right, btns[i].pRc->bottom, MulDiv(5, dpi, 96), MulDiv(5, dpi, 96));
        SelectObject(hdc, oldPen);
        SelectObject(hdc, oldBr);
        DeleteObject(hPenB);
        DeleteObject(hbrBtn);

        SelectObject(hdc, btns[i].isActive ? hFontBold : hFontInfo);
        SetTextColor(hdc, btns[i].isActive ? RGB(255, 255, 255) : (isHover ? RGB(255, 255, 255) : RGB(200, 200, 200)));
        DrawTextW(hdc, btns[i].text, -1, btns[i].pRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        bx += btnViewW + MulDiv(5, dpi, 96);
    }

    SelectObject(hdc, oldFont);
    DeleteObject(hFontBold);
    DeleteObject(hFontInfo);
}

void MainWindow::DrawBottomNavBar(HDC hdc, const RECT& rcClient) {
    if (!m_showBottomNav || m_fileList.GetCount() <= 1) return;

    UINT dpi = GetDpiForWindow(m_hWnd);
    int clientW = rcClient.right - rcClient.left;
    int clientH = rcClient.bottom - rcClient.top;

    int barW = MulDiv(480, dpi, 96);
    if (barW > clientW - MulDiv(20, dpi, 96)) barW = clientW - MulDiv(20, dpi, 96);
    int barH = MulDiv(46, dpi, 96);
    int barX = (clientW - barW) / 2;
    int barY = clientH - barH - MulDiv(16, dpi, 96);

    RECT rcBar = { barX, barY, barX + barW, barY + barH };

    // 반투명 플로팅 컨트롤 바 배경
    HBRUSH hbrBar = CreateSolidBrush(RGB(24, 24, 24));
    HPEN hPen = CreatePen(PS_SOLID, 1, RGB(70, 70, 70));
    HGDIOBJ oldBr = SelectObject(hdc, hbrBar);
    HGDIOBJ oldPen = SelectObject(hdc, hPen);
    RoundRect(hdc, rcBar.left, rcBar.top, rcBar.right, rcBar.bottom, MulDiv(10, dpi, 96), MulDiv(10, dpi, 96));
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(hPen);
    DeleteObject(hbrBar);

    int btnW = MulDiv(68, dpi, 96);
    int btnH = barH - MulDiv(12, dpi, 96);
    int btnY = barY + MulDiv(6, dpi, 96);

    // 1. [◀ 이전] 버튼
    m_rcPrevBtn = { barX + MulDiv(8, dpi, 96), btnY, barX + MulDiv(8, dpi, 96) + btnW, btnY + btnH };
    COLORREF clrPrev = m_hoverPrevBtn ? RGB(45, 125, 230) : RGB(40, 40, 40);
    HBRUSH hbrPrev = CreateSolidBrush(clrPrev);
    HPEN hPenBtn = CreatePen(PS_SOLID, 1, m_hoverPrevBtn ? RGB(80, 160, 255) : RGB(60, 60, 60));
    SelectObject(hdc, hbrPrev);
    SelectObject(hdc, hPenBtn);
    RoundRect(hdc, m_rcPrevBtn.left, m_rcPrevBtn.top, m_rcPrevBtn.right, m_rcPrevBtn.bottom, MulDiv(6, dpi, 96), MulDiv(6, dpi, 96));
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(hPenBtn);
    DeleteObject(hbrPrev);

    // 2. 우측 [인덱스 카운터] 및 [다음 ▶] 버튼 위치
    int countW = MulDiv(76, dpi, 96);
    int nextBtnX = barX + barW - MulDiv(8, dpi, 96) - countW - MulDiv(6, dpi, 96) - btnW;
    m_rcNextBtn = { nextBtnX, btnY, nextBtnX + btnW, btnY + btnH };

    COLORREF clrNext = m_hoverNextBtn ? RGB(45, 125, 230) : RGB(40, 40, 40);
    HBRUSH hbrNext = CreateSolidBrush(clrNext);
    HPEN hPenNext = CreatePen(PS_SOLID, 1, m_hoverNextBtn ? RGB(80, 160, 255) : RGB(60, 60, 60));
    SelectObject(hdc, hbrNext);
    SelectObject(hdc, hPenNext);
    RoundRect(hdc, m_rcNextBtn.left, m_rcNextBtn.top, m_rcNextBtn.right, m_rcNextBtn.bottom, MulDiv(6, dpi, 96), MulDiv(6, dpi, 96));
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(hPenNext);
    DeleteObject(hbrNext);

    // 3. 중앙 [탐색 스크롤 트랙바]
    int trackPadX = MulDiv(10, dpi, 96);
    int trackLeft = m_rcPrevBtn.right + trackPadX;
    int trackRight = m_rcNextBtn.left - trackPadX;
    int trackW = trackRight - trackLeft;

    int barMidY = barY + barH / 2;
    int trackH = MulDiv(6, dpi, 96);
    int trackTop = barMidY - trackH / 2;
    int trackBottom = trackTop + trackH;

    m_rcTrackbar = { trackLeft, barY + MulDiv(4, dpi, 96), trackRight, barY + barH - MulDiv(4, dpi, 96) };

    // 트랙바 배경 그리기 (어두운 레일)
    HBRUSH hbrTrackBg = CreateSolidBrush(RGB(50, 50, 50));
    HPEN hPenTrackBg = CreatePen(PS_SOLID, 1, RGB(70, 70, 70));
    SelectObject(hdc, hbrTrackBg);
    SelectObject(hdc, hPenTrackBg);
    RoundRect(hdc, trackLeft, trackTop, trackRight, trackBottom, trackH, trackH);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(hPenTrackBg);
    DeleteObject(hbrTrackBg);

    // 진행된 비율만큼 채워진 바 그리기
    int curIdx = m_fileList.GetCurrentIndex();
    int totalCount = (int)m_fileList.GetCount();
    float ratio = 0.0f;
    if (totalCount > 1) {
        ratio = (float)curIdx / (float)(totalCount - 1);
    }
    int fillW = (int)(ratio * trackW);

    if (fillW > 0) {
        HBRUSH hbrFill = CreateSolidBrush(RGB(45, 125, 230));
        HPEN hPenFill = CreatePen(PS_SOLID, 1, RGB(70, 150, 255));
        SelectObject(hdc, hbrFill);
        SelectObject(hdc, hPenFill);
        RoundRect(hdc, trackLeft, trackTop, trackLeft + fillW, trackBottom, trackH, trackH);
        SelectObject(hdc, oldPen);
        SelectObject(hdc, oldBr);
        DeleteObject(hPenFill);
        DeleteObject(hbrFill);
    }

    // 원형 썸(Thumb) 핸들 그리기
    int thumbX = trackLeft + fillW;
    int thumbR = MulDiv(7, dpi, 96);
    if (m_hoverTrackbar || m_isDraggingTrackbar) thumbR += MulDiv(2, dpi, 96);

    m_rcTrackThumb = { thumbX - thumbR - 2, barMidY - thumbR - 2, thumbX + thumbR + 2, barMidY + thumbR + 2 };

    COLORREF clrThumbBg = (m_isDraggingTrackbar || m_hoverTrackbar) ? RGB(255, 255, 255) : RGB(230, 230, 230);
    COLORREF clrThumbBorder = RGB(45, 125, 230);
    HBRUSH hbrThumb = CreateSolidBrush(clrThumbBg);
    HPEN hPenThumb = CreatePen(PS_SOLID, MulDiv(2, dpi, 96), clrThumbBorder);
    SelectObject(hdc, hbrThumb);
    SelectObject(hdc, hPenThumb);
    Ellipse(hdc, thumbX - thumbR, barMidY - thumbR, thumbX + thumbR, barMidY + thumbR);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(hPenThumb);
    DeleteObject(hbrThumb);

    // 4. 버튼 텍스트 및 인덱스 카운터
    SetBkMode(hdc, TRANSPARENT);
    HFONT hFontBtn = CreateFontW(-MulDiv(13, dpi, 96), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"맑은 고딕");
    HGDIOBJ oldFont = SelectObject(hdc, hFontBtn);

    SetTextColor(hdc, RGB(255, 255, 255));
    DrawTextW(hdc, L"◀ 이전", -1, &m_rcPrevBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    DrawTextW(hdc, L"다음 ▶", -1, &m_rcNextBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // 인덱스 카운터
    RECT rcCount = { m_rcNextBtn.right + MulDiv(6, dpi, 96), btnY, barX + barW - MulDiv(8, dpi, 96), btnY + btnH };
    wchar_t indexStr[64];
    swprintf_s(indexStr, L"%d / %d", curIdx + 1, totalCount);
    SetTextColor(hdc, RGB(210, 210, 210));
    DrawTextW(hdc, indexStr, -1, &rcCount, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, oldFont);
    DeleteObject(hFontBtn);
}
