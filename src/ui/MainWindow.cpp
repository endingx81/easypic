#include "MainWindow.h"
#include "ExifDialog.h"
#include "SettingsDialog.h"
#include "ImageBatchDialog.h"
#include "../../../common/AiOpenUpdater.h"
#include <commdlg.h>

MainWindow& MainWindow::Instance() {
    static MainWindow instance;
    return instance;
}

MainWindow::MainWindow() {
    SettingsDialog::LoadConfigFromRegistry(m_config);
    m_viewMode = m_config.defaultViewMode;
    m_showOverlay = m_config.showOverlayInfo;
    ImageEngine::Instance().SetAutoRotate(m_config.autoRotateExif);
}

MainWindow::~MainWindow() {
    if (m_animTimerId) {
        KillTimer(m_hWnd, m_animTimerId);
        m_animTimerId = 0;
    }
    if (m_toastTimerId) {
        KillTimer(m_hWnd, m_toastTimerId);
        m_toastTimerId = 0;
    }
    if (m_hLogoBmp) {
        DeleteObject(m_hLogoBmp);
        m_hLogoBmp = nullptr;
    }
}

void MainWindow::EnsureEmptyLogoLoaded() {
    if (m_hLogoBmp) return;

    HINSTANCE hInst = m_hInstance ? m_hInstance : GetModuleHandleW(nullptr);
    HICON hIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 256, 256, LR_DEFAULTCOLOR);
    if (!hIcon) {
        hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON));
    }
    if (!hIcon) return;

    IWICImagingFactory* pFactory = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pFactory))) && pFactory) {
        IWICBitmap* pWicBmp = nullptr;
        if (SUCCEEDED(pFactory->CreateBitmapFromHICON(hIcon, &pWicBmp)) && pWicBmp) {
            UINT w = 0, h = 0;
            pWicBmp->GetSize(&w, &h);
            IWICFormatConverter* pConv = nullptr;
            if (w > 0 && h > 0 && SUCCEEDED(pFactory->CreateFormatConverter(&pConv)) && pConv) {
                if (SUCCEEDED(pConv->Initialize(pWicBmp, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0f, WICBitmapPaletteTypeCustom))) {
                    BITMAPINFO bmi = {};
                    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                    bmi.bmiHeader.biWidth = (LONG)w;
                    bmi.bmiHeader.biHeight = -(LONG)h;
                    bmi.bmiHeader.biPlanes = 1;
                    bmi.bmiHeader.biBitCount = 32;
                    bmi.bmiHeader.biCompression = BI_RGB;

                    void* pBits = nullptr;
                    HDC hdcScreen = GetDC(nullptr);
                    HBITMAP hBmp = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, &pBits, nullptr, 0);
                    ReleaseDC(nullptr, hdcScreen);

                    if (hBmp && pBits) {
                        if (SUCCEEDED(pConv->CopyPixels(nullptr, w * 4, w * h * 4, (BYTE*)pBits))) {
                            m_hLogoBmp = hBmp;
                            m_logoW = w;
                            m_logoH = h;
                        } else {
                            DeleteObject(hBmp);
                        }
                    }
                }
                pConv->Release();
            }
            pWicBmp->Release();
        }
        pFactory->Release();
    }

    DestroyIcon(hIcon);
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

    if (m_fileList.Scan(filePath)) {
        LogDebug(L"[MainWindow::OpenFile] Scan OK, total=%d, currentIdx=%d", 
            (int)m_fileList.GetCount(), m_fileList.GetCurrentIndex());

        // 압축 파일(.zip, .cbz)을 열면 자동으로 2페이지 만화보기 모드 활성화
        if (m_fileList.IsArchiveMode()) {
            m_comicTwoPage = true;
        }

        LoadCurrentFile();
    } else {
        LogDebug(L"[MainWindow::OpenFile] Scan FAILED!");
    }
}

bool MainWindow::IsCurrentWideImage() const {
    if (!m_currentImage || m_currentImage->frames.empty()) return false;
    const auto& f = m_currentImage->frames[m_currentImage->currentFrame];
    // 가로가 세로보다 15% 이상 넓은 경우 와이드 2페이지 합본으로 판별
    return (f.width > 0 && f.height > 0 && f.width > (UINT)(f.height * 1.15f));
}

void MainWindow::OpenFileDialog() {
    wchar_t szFile[MAX_PATH] = { 0 };
    OPENFILENAMEW ofn = { sizeof(OPENFILENAMEW) };
    ofn.hwndOwner = m_hWnd;
    ofn.lpstrFilter = L"모든 만화 및 이미지 파일 (*.zip;*.cbz;*.jpg;*.png;*.webp;...)\0*.zip;*.cbz;*.jpg;*.jpeg;*.png;*.webp;*.bmp;*.gif;*.tiff;*.tif\0압축 파일 (*.zip;*.cbz)\0*.zip;*.cbz\0모든 파일 (*.*)\0*.*\0";
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) {
        OpenFile(szFile);
    }
}

void MainWindow::OpenFolderDialog() {
    IFileDialog* pfd = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd));
    if (SUCCEEDED(hr) && pfd) {
        DWORD dwOptions;
        if (SUCCEEDED(pfd->GetOptions(&dwOptions))) {
            pfd->SetOptions(dwOptions | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        }
        pfd->SetTitle(L"만화 이미지가 포함된 폴더를 선택하세요");
        if (SUCCEEDED(pfd->Show(m_hWnd))) {
            IShellItem* psi = nullptr;
            if (SUCCEEDED(pfd->GetResult(&psi)) && psi) {
                LPWSTR pszPath = nullptr;
                if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &pszPath)) && pszPath) {
                    m_comicTwoPage = true;
                    OpenFile(pszPath);
                    CoTaskMemFree(pszPath);
                }
                psi->Release();
            }
        }
        pfd->Release();
    }
}

void MainWindow::GetVisibleIndices(int& outIdx1, int& outIdx2) const {
    int cur = m_fileList.GetCurrentIndex();
    int count = (int)m_fileList.GetCount();
    if (count <= 0 || cur < 0) {
        outIdx1 = -1;
        outIdx2 = -1;
        return;
    }

    if (!m_comicTwoPage || count == 1) {
        outIdx1 = cur;
        outIdx2 = -1;
        return;
    }

    // 현재 이미지가 와이드(가로 > 세로)이고 자동 분할이 켜져 있다면, 1장에 2페이지가 있으므로 단독 로드
    if (m_comicSplitWide && IsCurrentWideImage()) {
        outIdx1 = cur;
        outIdx2 = -1;
        return;
    }

    // 첫 장(표지) 단독 1장 보기 옵션
    if (m_comicCoverFirst) {
        if (cur == 0) {
            outIdx1 = 0;
            outIdx2 = -1;
            return;
        }

        // 1번부터 2장씩 쌍 (1-2, 3-4, 5-6...)
        int pairStart = ((cur - 1) / 2) * 2 + 1;
        outIdx1 = pairStart;
        outIdx2 = (pairStart + 1 < count) ? (pairStart + 1) : -1;
    } else {
        // 0번부터 2장씩 쌍 (0-1, 2-3, 4-5...)
        int pairStart = (cur / 2) * 2;
        outIdx1 = pairStart;
        outIdx2 = (pairStart + 1 < count) ? (pairStart + 1) : -1;
    }
}

void MainWindow::ToggleComicTwoPage() {
    m_comicTwoPage = !m_comicTwoPage;
    LoadCurrentFile();
}

void MainWindow::SetComicRTL(bool rtl) {
    if (m_comicRTL != rtl) {
        m_comicRTL = rtl;
        UpdateTitleBar();
        InvalidateRect(m_hWnd, nullptr, FALSE);
    }
}

void MainWindow::SetComicCoverFirst(bool coverFirst) {
    if (m_comicCoverFirst != coverFirst) {
        m_comicCoverFirst = coverFirst;
        LoadCurrentFile();
    }
}

void MainWindow::ToggleComicSplitWide() {
    m_comicSplitWide = !m_comicSplitWide;
    LoadCurrentFile();
}

void MainWindow::NavigateNext() {
    int count = (int)m_fileList.GetCount();
    if (count <= 0) return;

    if (m_comicTwoPage) {
        int cur = m_fileList.GetCurrentIndex();
        int step = (m_comicSplitWide && IsCurrentWideImage()) ? 1 : 2;

        int nextIdx = cur;
        if (m_comicCoverFirst && cur == 0) {
            nextIdx = (count > 1) ? 1 : 0;
        } else if (step == 1) {
            nextIdx = (cur + 1) % count;
        } else {
            int pairStart = m_comicCoverFirst ? (((cur - 1) / 2) * 2 + 1) : ((cur / 2) * 2);
            nextIdx = pairStart + 2;
            if (nextIdx >= count) {
                nextIdx = 0; // 처음으로 루프
            }
        }
        m_fileList.SetCurrentIndex(nextIdx);
    } else {
        m_fileList.GetNextPath();
    }
    LoadCurrentFile();
}

void MainWindow::NavigatePrev() {
    int count = (int)m_fileList.GetCount();
    if (count <= 0) return;

    if (m_comicTwoPage) {
        int cur = m_fileList.GetCurrentIndex();
        int step = (m_comicSplitWide && IsCurrentWideImage()) ? 1 : 2;

        int prevIdx = cur;
        if (m_comicCoverFirst && (cur == 1 || cur == 2)) {
            prevIdx = 0; // 표지로 이동
        } else if (step == 1) {
            prevIdx = (cur - 1 + count) % count;
        } else if (cur == 0) {
            // 마지막 쌍으로 이동
            if (m_comicCoverFirst) {
                int lastPairStart = ((count - 2) / 2) * 2 + 1;
                prevIdx = (lastPairStart > 0) ? lastPairStart : 0;
            } else {
                prevIdx = ((count - 1) / 2) * 2;
            }
        } else {
            int pairStart = m_comicCoverFirst ? (((cur - 1) / 2) * 2 + 1) : ((cur / 2) * 2);
            prevIdx = pairStart - 2;
            if (prevIdx < 0) {
                prevIdx = 0;
            }
        }
        m_fileList.SetCurrentIndex(prevIdx);
    } else {
        m_fileList.GetPrevPath();
    }
    LoadCurrentFile();
}

void MainWindow::ReloadCurrentImage() {
    LoadCurrentFile();
    if (m_hWnd) {
        InvalidateRect(m_hWnd, nullptr, FALSE);
    }
}

void MainWindow::UpdateTitleBar() {
    int cur = m_fileList.GetCurrentIndex();
    int count = (int)m_fileList.GetCount();
    if (count <= 0) {
        SetWindowTextW(m_hWnd, L"EasyPic - 이미지가 없습니다.");
        return;
    }

    wchar_t title[512] = { 0 };
    int idx1 = -1, idx2 = -1;
    GetVisibleIndices(idx1, idx2);

    const FileItem* item1 = m_fileList.GetItemAt(idx1);
    std::wstring name1 = item1 ? item1->displayName : L"";

    if (m_comicTwoPage && m_comicSplitWide && IsCurrentWideImage()) {
        swprintf_s(title, L"[%d / %d] %s - EasyPic [만화 2페이지 가운데 분할 (%s)]",
            cur + 1, count, name1.c_str(), m_comicRTL ? L"우➡️좌" : L"좌➡️우");
    } else if (m_comicTwoPage && idx2 >= 0) {
        const FileItem* item2 = m_fileList.GetItemAt(idx2);
        std::wstring name2 = item2 ? item2->displayName : L"";
        LPCWSTR dirStr = m_comicRTL ? L"우➡️좌" : L"좌➡️우";

        swprintf_s(title, L"[%d-%d / %d] %s | %s - EasyPic [만화 2페이지 (%s)]",
            idx1 + 1, idx2 + 1, count,
            name1.c_str(), name2.c_str(), dirStr);
    } else {
        LPCWSTR coverPrefix = (m_comicTwoPage && m_comicCoverFirst && idx1 == 0) ? L"(표지) " : L"";
        LPCWSTR comicTag = m_comicTwoPage ? L" [만화]" : L"";

        if (m_currentImage) {
            if (m_currentImage->isIconMultiFrame) {
                swprintf_s(title, L"[%d / %d] %s%s - 아이콘 멀티 규격 (%d개) - EasyPic%s",
                    cur + 1, count, coverPrefix, name1.c_str(),
                    (int)m_currentImage->frames.size(), comicTag);
            } else {
                swprintf_s(title, L"[%d / %d] %s%s (%u x %u) - EasyPic%s",
                    cur + 1, count, coverPrefix, name1.c_str(),
                    m_currentImage->totalWidth, m_currentImage->totalHeight, comicTag);
            }
        } else {
            swprintf_s(title, L"[%d / %d] %s%s - 불러오기 실패 - EasyPic",
                cur + 1, count, coverPrefix, name1.c_str());
        }
    }

    SetWindowTextW(m_hWnd, title);
}

void MainWindow::LoadCurrentFile() {
    int count = (int)m_fileList.GetCount();
    if (count <= 0) {
        m_currentImage.reset();
        m_secondImage.reset();
        UpdateTitleBar();
        InvalidateRect(m_hWnd, nullptr, TRUE);
        return;
    }

    if (m_animTimerId) {
        KillTimer(m_hWnd, m_animTimerId);
        m_animTimerId = 0;
    }

    int cur = m_fileList.GetCurrentIndex();
    if (cur < 0) cur = 0;

    int idx1 = cur;
    int idx2 = -1;

    // 첫 번째 이미지 로드
    const FileItem* item1 = m_fileList.GetItemAt(idx1);
    if (item1) {
        m_currentImage = ImageEngine::Instance().LoadItem(*item1);
    } else {
        m_currentImage.reset();
    }

    // 로드된 실제 이미지를 바탕으로 2페이지/와이드 여부 판별
    if (m_comicTwoPage && m_currentImage) {
        if (m_comicSplitWide && IsCurrentWideImage()) {
            // 와이드(2페이지 합본) 이미지는 1장에 2페이지가 있으므로 단독 분할 렌더링
            idx2 = -1;
            m_secondImage.reset();
            m_secondIndex = -1;
        } else if (m_comicCoverFirst && cur == 0) {
            // 첫 장 표지는 1장 단독
            idx2 = -1;
            m_secondImage.reset();
            m_secondIndex = -1;
        } else {
            // 2페이지 짝 맞춤 로딩
            int pairStart = m_comicCoverFirst ? (((cur - 1) / 2) * 2 + 1) : ((cur / 2) * 2);
            if (pairStart + 1 < count) {
                idx2 = pairStart + 1;
                const FileItem* item2 = m_fileList.GetItemAt(idx2);
                if (item2) {
                    m_secondImage = ImageEngine::Instance().LoadItem(*item2);
                    m_secondIndex = idx2;
                } else {
                    m_secondImage.reset();
                    m_secondIndex = -1;
                }
            } else {
                m_secondImage.reset();
                m_secondIndex = -1;
            }
        }
    } else {
        m_secondImage.reset();
        m_secondIndex = -1;
    }

    // 회전/반전 초기화
    m_rotationAngle = 0;
    m_flipH = false;
    m_flipV = false;

    // EXIF 메타데이터 로드 (오버레이가 켜져 있거나 대화상자가 열려있을 때만 스마트 로드)
    m_currentExif = ExifData{};
    m_exifLoadedForCurrent = false;
    if (item1 && !item1->isFromArchive && (m_showOverlay || ExifDialog::IsOpen())) {
        ExifManager::Instance().LoadExif(item1->filePath, m_currentExif);
        m_exifLoadedForCurrent = true;
        if (ExifDialog::IsOpen()) {
            ExifDialog::UpdatePath(item1->filePath);
        }
    }

    // 프리페칭 요청 (앞뒤 2개 아이템으로 안정화하여 디스크 병목 방어)
    auto prefetchItems = m_fileList.GetAdjacentItems(2);
    ImageEngine::Instance().RequestPrefetchItems(prefetchItems);

    RecalculateLayout();
    UpdateTitleBar();

    // GIF 애니메이션 타이머 (단독 보기일 때만)
    if (!m_secondImage && m_currentImage && m_currentImage->isAnimated && m_currentImage->frames.size() > 1) {
        UINT delay = m_currentImage->frames[0].delayMs;
        if (delay < 20) delay = 100;
        m_animTimerId = SetTimer(m_hWnd, 1001, delay, nullptr);
    }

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

void MainWindow::CopyPathToClipboard() {
    const FileItem* item = m_fileList.GetCurrentItem();
    if (!item || item->filePath.empty()) return;

    std::wstring pathToCopy = item->filePath;
    if (item->isFromArchive && !item->displayName.empty()) {
        std::wstring inner = item->displayName;
        std::replace(inner.begin(), inner.end(), L'/', L'\\');
        if (!inner.empty() && inner.front() == L'\\') {
            inner.erase(inner.begin());
        }
        pathToCopy += L"\\" + inner;
    }

    size_t byteCount = (pathToCopy.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, byteCount);
    if (!hMem) return;

    void* pMem = GlobalLock(hMem);
    if (!pMem) {
        GlobalFree(hMem);
        return;
    }
    memcpy(pMem, pathToCopy.c_str(), byteCount);
    GlobalUnlock(hMem);

    if (OpenClipboard(m_hWnd)) {
        EmptyClipboard();
        if (!SetClipboardData(CF_UNICODETEXT, hMem)) {
            GlobalFree(hMem);
        }
        CloseClipboard();
        ShowToast(L"이미지 경로가 클립보드에 복사되었습니다.\n" + pathToCopy);
    } else {
        GlobalFree(hMem);
    }
}

void MainWindow::ShowToast(const std::wstring& text, UINT durationMs) {
    m_toastText = text;
    if (m_toastTimerId) {
        KillTimer(m_hWnd, m_toastTimerId);
        m_toastTimerId = 0;
    }
    if (m_hWnd && IsWindow(m_hWnd)) {
        m_toastTimerId = SetTimer(m_hWnd, 1002, durationMs, nullptr);
        InvalidateRect(m_hWnd, nullptr, FALSE);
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
        } else if (wParam == 1002) {
            KillTimer(hWnd, 1002);
            m_toastTimerId = 0;
            m_toastText.clear();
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
                NavigateNext();
            } else {
                NavigatePrev();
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
                ToggleOverlay();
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

        HMENU hMenu = MenuHelper::CreateImageContextMenu(dpi, m_comicTwoPage, m_comicRTL, m_comicCoverFirst, m_comicSplitWide);

        bool hasFile = (m_fileList.GetCurrentItem() != nullptr);
        EnableMenuItem(hMenu, IDM_FILE_COPY_PATH, MF_BYCOMMAND | (hasFile ? MF_ENABLED : MF_GRAYED));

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
        case IDM_COMIC_OPEN_FILE:
            OpenFileDialog();
            break;
        case IDM_COMIC_OPEN_FOLDER:
            OpenFolderDialog();
            break;
        case IDM_COMIC_SPLIT_WIDE:
            ToggleComicSplitWide();
            break;
        case IDM_COMIC_TWO_PAGE:
            ToggleComicTwoPage();
            break;
        case IDM_COMIC_RTL:
            SetComicRTL(true);
            break;
        case IDM_COMIC_LTR:
            SetComicRTL(false);
            break;
        case IDM_COMIC_COVER:
            SetComicCoverFirst(!m_comicCoverFirst);
            break;
        case IDM_PREV_IMAGE:
            NavigatePrev();
            break;
        case IDM_NEXT_IMAGE:
            NavigateNext();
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
        case IDM_FILE_COPY_PATH:
            CopyPathToClipboard();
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
        case IDM_CHECK_UPDATE:
            AiOpenUpdater::CheckAndUpdateAsync(hWnd, L"easypic", L"EasyPic", L"1.4.11");
            break;
        case IDM_SETTINGS: {
            AppConfig oldConfig = m_config;
            if (SettingsDialog::Show(hWnd, m_config) == IDOK) {
                if (oldConfig.defaultViewMode != m_config.defaultViewMode) {
                    SetViewMode(m_config.defaultViewMode);
                }
                if (oldConfig.showOverlayInfo != m_config.showOverlayInfo) {
                    m_showOverlay = m_config.showOverlayInfo;
                    if (m_showOverlay && !m_exifLoadedForCurrent) {
                        int idx1 = -1, idx2 = -1;
                        GetVisibleIndices(idx1, idx2);
                        const FileItem* item1 = m_fileList.GetItemAt(idx1);
                        if (item1 && !item1->isFromArchive) {
                            ExifManager::Instance().LoadExif(item1->filePath, m_currentExif);
                            m_exifLoadedForCurrent = true;
                        }
                    }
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
            NavigatePrev();
            break;
        case VK_RIGHT:
        case VK_NEXT: // PageDown
        case VK_SPACE:
            NavigateNext();
            break;
        case 'D':
            if ((GetKeyState(VK_CONTROL) & 0x8000) == 0) {
                ToggleComicTwoPage();
            }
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
            ToggleOverlay();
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
            }
            break;
        case 'C':
            if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
                if ((GetKeyState(VK_SHIFT) & 0x8000) != 0) {
                    CopyPathToClipboard();
                } else {
                    CopyToClipboard();
                }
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

void MainWindow::RenderWideSplitSpread(HDC hdcMem, const RECT& rcClient) {
    if (!m_currentImage || m_currentImage->frames.empty()) return;
    const auto& curFrame = m_currentImage->frames[m_currentImage->currentFrame];
    if (!curFrame.hBitmap) return;

    int clientW = rcClient.right - rcClient.left;
    int clientH = rcClient.bottom - rcClient.top;
    if (clientW <= 0 || clientH <= 0) return;

    int fullW = curFrame.width;
    int fullH = curFrame.height;
    if (fullW <= 0 || fullH <= 0) return;

    int halfW = fullW / 2;
    int rightW = fullW - halfW;

    // 만화책(우->좌): 우측 화면에 원본의 우측 절반(halfW ~ fullW), 좌측 화면에 원본의 좌측 절반(0 ~ halfW)
    // 일반 책(좌->우): 좌측 화면에 원본의 좌측 절반, 우측 화면에 원본의 우측 절반
    int srcLeftX = m_comicRTL ? halfW : 0;
    int srcLeftW = m_comicRTL ? rightW : halfW;

    int srcRightX = m_comicRTL ? 0 : halfW;
    int srcRightW = m_comicRTL ? halfW : rightW;

    // 전체 가로폭과 높이를 클라이언트 화면에 맞추어 스케일링
    float scaleX = (float)clientW / (float)fullW;
    float scaleY = (float)clientH / (float)fullH;
    float fitScale = std::min(scaleX, scaleY);
    if (m_viewMode == ViewMode::FitWindow) {
        fitScale = std::min(1.0f, fitScale);
    }

    float finalScale = fitScale * (m_viewMode == ViewMode::FitWindow ? 1.0f : m_zoom);

    int dstTotalW = (int)round((float)fullW * finalScale);
    int dstH = (int)round((float)fullH * finalScale);
    int dstLeftW = (int)round((float)srcLeftW * finalScale);
    int dstRightW = dstTotalW - dstLeftW;

    // 화면 정중앙 배치 (오른쪽 쏠림 원천 차단)
    int startX = (clientW - dstTotalW) / 2;
    int startY = (clientH - dstH) / 2;
    if (m_zoom > 1.05f) {
        startX += m_offsetX;
        startY += m_offsetY;
    }

    HDC hdcSrc = CreateCompatibleDC(hdcMem);
    HGDIOBJ oldBm = SelectObject(hdcSrc, curFrame.hBitmap);
    SetStretchBltMode(hdcMem, HALFTONE);
    SetBrushOrgEx(hdcMem, 0, 0, nullptr);

    // 1. 좌측 페이지 렌더링
    StretchBlt(hdcMem, startX, startY, dstLeftW, dstH,
        hdcSrc, srcLeftX, 0, srcLeftW, fullH, SRCCOPY);

    // 2. 우측 페이지 렌더링
    StretchBlt(hdcMem, startX + dstLeftW, startY, dstRightW, dstH,
        hdcSrc, srcRightX, 0, srcRightW, fullH, SRCCOPY);

    // 3. 가운데 접힘선 (책등 1px 음영 라인)
    int gutterX = startX + dstLeftW;
    HPEN hPenGutter = CreatePen(PS_SOLID, 1, RGB(18, 18, 18));
    HGDIOBJ oldPen = SelectObject(hdcMem, hPenGutter);
    MoveToEx(hdcMem, gutterX, startY, nullptr);
    LineTo(hdcMem, gutterX, startY + dstH);
    SelectObject(hdcMem, oldPen);
    DeleteObject(hPenGutter);

    SelectObject(hdcSrc, oldBm);
    DeleteDC(hdcSrc);
}

void MainWindow::RenderTwoPageSpread(HDC hdcMem, const RECT& rcClient) {
    if (!m_currentImage || m_currentImage->frames.empty() ||
        !m_secondImage || m_secondImage->frames.empty()) {
        return;
    }

    int clientW = rcClient.right - rcClient.left;
    int clientH = rcClient.bottom - rcClient.top;
    if (clientW <= 0 || clientH <= 0) return;

    // 만화책 표준(우->좌): 우측이 1페이지(m_currentImage), 좌측이 2페이지(m_secondImage)
    // 일반 서적(좌->우): 좌측이 1페이지(m_currentImage), 우측이 2페이지(m_secondImage)
    std::shared_ptr<LoadedImage> leftImg = m_comicRTL ? m_secondImage : m_currentImage;
    std::shared_ptr<LoadedImage> rightImg = m_comicRTL ? m_currentImage : m_secondImage;

    const auto& fLeft = leftImg->frames[0];
    const auto& fRight = rightImg->frames[0];
    if (!fLeft.hBitmap || !fRight.hBitmap) return;

    int wL = fLeft.width;
    int hL = fLeft.height;
    int wR = fRight.width;
    int hR = fRight.height;

    if (wL <= 0 || hL <= 0 || wR <= 0 || hR <= 0) return;

    // 두 이미지를 동일한 기준 높이 H로 스케일링
    int targetH = std::max(hL, hR);
    float normWL = (float)wL * ((float)targetH / (float)hL);
    float normWR = (float)wR * ((float)targetH / (float)hR);
    float totalNormW = normWL + normWR;

    // 클라이언트 영역 맞춤 비율 계산
    float scaleX = (float)clientW / totalNormW;
    float scaleY = (float)clientH / (float)targetH;
    float fitScale = std::min(scaleX, scaleY);
    if (m_viewMode == ViewMode::FitWindow) {
        fitScale = std::min(1.0f, fitScale);
    }

    float finalScale = fitScale * (m_viewMode == ViewMode::FitWindow ? 1.0f : m_zoom);

    int finalWL = (int)round(normWL * finalScale);
    int finalWR = (int)round(normWR * finalScale);
    int finalH = (int)round((float)targetH * finalScale);
    int totalFinalW = finalWL + finalWR;

    // 화면 정중앙에 정확히 배치 (오른쪽 쏠림 원천 박멸)
    int startX = (clientW - totalFinalW) / 2;
    int startY = (clientH - finalH) / 2;
    if (m_zoom > 1.05f) {
        startX += m_offsetX;
        startY += m_offsetY;
    }

    // 좌측 이미지 출력
    HDC hdcSrcL = CreateCompatibleDC(hdcMem);
    HGDIOBJ oldBmL = SelectObject(hdcSrcL, fLeft.hBitmap);
    SetStretchBltMode(hdcMem, HALFTONE);
    SetBrushOrgEx(hdcMem, 0, 0, nullptr);
    StretchBlt(hdcMem, startX, startY, finalWL, finalH, hdcSrcL, 0, 0, wL, hL, SRCCOPY);
    SelectObject(hdcSrcL, oldBmL);
    DeleteDC(hdcSrcL);

    // 우측 이미지 출력
    HDC hdcSrcR = CreateCompatibleDC(hdcMem);
    HGDIOBJ oldBmR = SelectObject(hdcSrcR, fRight.hBitmap);
    SetStretchBltMode(hdcMem, HALFTONE);
    SetBrushOrgEx(hdcMem, 0, 0, nullptr);
    StretchBlt(hdcMem, startX + finalWL, startY, finalWR, finalH, hdcSrcR, 0, 0, wR, hR, SRCCOPY);
    SelectObject(hdcSrcR, oldBmR);
    DeleteDC(hdcSrcR);

    // 중앙 접힘선 (책등 1px 음영 라인)
    int gutterX = startX + finalWL;
    HPEN hPenGutter = CreatePen(PS_SOLID, 1, RGB(24, 24, 24));
    HGDIOBJ oldPen = SelectObject(hdcMem, hPenGutter);
    MoveToEx(hdcMem, gutterX, startY, nullptr);
    LineTo(hdcMem, gutterX, startY + finalH);
    SelectObject(hdcMem, oldPen);
    DeleteObject(hPenGutter);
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
    if (m_comicTwoPage && m_comicSplitWide && IsCurrentWideImage()) {
        RenderWideSplitSpread(hdcMem, rc);
    } else if (m_comicTwoPage && m_secondImage && !m_secondImage->frames.empty() && m_currentImage && !m_currentImage->frames.empty()) {
        RenderTwoPageSpread(hdcMem, rc);
    } else if (m_currentImage && !m_currentImage->frames.empty()) {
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
        // 이미지가 없을 때: 프로그램 아이콘을 가운데 크게 표시 + 안내 문구
        EnsureEmptyLogoLoaded();

        UINT dpi = GetDpiForWindow(m_hWnd);
        if (dpi == 0) dpi = 96;

        int logoSize = MulDiv(180, dpi, 96);
        int maxSide = std::min(clientW, clientH) * 42 / 100;
        if (logoSize > maxSide) {
            logoSize = std::max(48, maxSide);
        }

        int gap1 = MulDiv(18, dpi, 96);
        int titleH = MulDiv(34, dpi, 96);
        int gap2 = MulDiv(8, dpi, 96);
        int subH = MulDiv(48, dpi, 96);

        int totalH = (m_hLogoBmp ? (logoSize + gap1) : 0) + titleH + gap2 + subH;
        int startY = std::max((int)MulDiv(16, dpi, 96), (clientH - totalH) / 2);

        int curY = startY;
        if (m_hLogoBmp && m_logoW > 0 && m_logoH > 0) {
            int logoX = (clientW - logoSize) / 2;
            HDC hdcLogo = CreateCompatibleDC(hdc);
            HGDIOBJ oldLogoBm = SelectObject(hdcLogo, m_hLogoBmp);

            SetStretchBltMode(hdcMem, HALFTONE);
            SetBrushOrgEx(hdcMem, 0, 0, nullptr);

            BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
            GdiAlphaBlend(hdcMem, logoX, curY, logoSize, logoSize, hdcLogo, 0, 0, m_logoW, m_logoH, bf);

            SelectObject(hdcLogo, oldLogoBm);
            DeleteDC(hdcLogo);
            curY += logoSize + gap1;
        }

        bool isLightBg = (m_config.bgTheme == BgTheme::LightGray);
        SetBkMode(hdcMem, TRANSPARENT);

        HFONT hTitleFont = CreateFontW(-MulDiv(24, dpi, 96), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"맑은 고딕");
        HGDIOBJ oldFont = SelectObject(hdcMem, hTitleFont);
        SetTextColor(hdcMem, isLightBg ? RGB(30, 34, 42) : RGB(240, 244, 250));
        RECT rcTitle = { 0, curY, clientW, curY + titleH };
        DrawTextW(hdcMem, L"EasyPic", -1, &rcTitle, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdcMem, oldFont);
        DeleteObject(hTitleFont);

        curY += titleH + gap2;

        HFONT hSubFont = CreateFontW(-MulDiv(14, dpi, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"맑은 고딕");
        oldFont = SelectObject(hdcMem, hSubFont);
        SetTextColor(hdcMem, isLightBg ? RGB(90, 95, 105) : RGB(170, 176, 186));
        RECT rcText = { MulDiv(24, dpi, 96), curY, clientW - MulDiv(24, dpi, 96), curY + subH };
        DrawTextW(hdcMem, L"열려있는 이미지가 없습니다.\n이미지 파일을 창 안으로 드래그 앤 드롭하거나 Ctrl+O / 우클릭으로 여세요.", -1, &rcText, DT_CENTER | DT_TOP | DT_WORDBREAK);
        SelectObject(hdcMem, oldFont);
        DeleteObject(hSubFont);
    }

    // 좌측 상단 정보 오버레이 렌더링 (상단 툴바가 떠있을 때는 툴바 아래로 내려 겹침 방지)
    DrawTopLeftInfo(hdcMem, rc);

    // 상단 마우스 호버 컨트롤 툴바 렌더링 (정보 및 표시 방식 조정)
    DrawTopToolbar(hdcMem, rc);

    // 하단 마우스 호버 네비게이션 바 렌더링
    DrawBottomNavBar(hdcMem, rc);

    // 알림 토스트 메시지 렌더링
    DrawToast(hdcMem, rc);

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

void MainWindow::ToggleOverlay() {
    m_showOverlay = !m_showOverlay;
    if (m_showOverlay && !m_exifLoadedForCurrent) {
        int idx1 = -1, idx2 = -1;
        GetVisibleIndices(idx1, idx2);
        const FileItem* item1 = m_fileList.GetItemAt(idx1);
        if (item1 && !item1->isFromArchive) {
            ExifManager::Instance().LoadExif(item1->filePath, m_currentExif);
            m_exifLoadedForCurrent = true;
        }
    }
    InvalidateRect(m_hWnd, nullptr, FALSE);
}

void MainWindow::DrawTopLeftInfo(HDC hdc, const RECT& rcClient) {
    if (!m_showOverlay || !m_currentImage) return;

    UINT dpi = GetDpiForWindow(m_hWnd);
    int padX = MulDiv(10, dpi, 96);
    int padY = MulDiv(8, dpi, 96);
    int startX = MulDiv(15, dpi, 96);
    int startY = m_showTopToolbar ? MulDiv(58, dpi, 96) : MulDiv(15, dpi, 96);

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
    lines.push_back(L"[Tab] / [ℹ️ 정보] : 오버레이 끄기");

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
        } else if (i == lines.size() - 1) {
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
    COLORREF bgExif = m_showOverlay ? RGB(45, 125, 230) : (hoverExif ? RGB(55, 55, 55) : RGB(38, 38, 38));
    COLORREF borderExif = m_showOverlay ? RGB(90, 160, 255) : (hoverExif ? RGB(90, 90, 90) : RGB(60, 60, 60));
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

void MainWindow::DrawToast(HDC hdc, const RECT& rcClient) {
    if (m_toastText.empty()) return;

    UINT dpi = GetDpiForWindow(m_hWnd);
    if (dpi == 0) dpi = 96;

    int clientW = rcClient.right - rcClient.left;
    int clientH = rcClient.bottom - rcClient.top;
    if (clientW < 100 || clientH < 100) return;

    HFONT hFont = CreateFontW(-MulDiv(13, dpi, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"맑은 고딕");
    HGDIOBJ oldFont = SelectObject(hdc, hFont);

    int maxTextW = std::max((int)MulDiv(220, dpi, 96), clientW - MulDiv(80, dpi, 96));
    RECT rcCalc = { 0, 0, maxTextW, 0 };
    DrawTextW(hdc, m_toastText.c_str(), -1, &rcCalc, DT_CALCRECT | DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);

    int padX = MulDiv(18, dpi, 96);
    int padY = MulDiv(10, dpi, 96);
    int boxW = std::min(clientW - MulDiv(32, dpi, 96), (int)(rcCalc.right - rcCalc.left) + padX * 2);
    int boxH = (rcCalc.bottom - rcCalc.top) + padY * 2;
    int bottomMargin = m_showBottomNav ? MulDiv(74, dpi, 96) : MulDiv(28, dpi, 96);
    int boxX = (clientW - boxW) / 2;
    int boxY = std::max((int)MulDiv(20, dpi, 96), clientH - boxH - bottomMargin);

    HBRUSH hbrBg = CreateSolidBrush(RGB(26, 30, 36));
    HPEN hPen = CreatePen(PS_SOLID, 1, RGB(70, 145, 240));
    HGDIOBJ oldBr = SelectObject(hdc, hbrBg);
    HGDIOBJ oldPen = SelectObject(hdc, hPen);
    RoundRect(hdc, boxX, boxY, boxX + boxW, boxY + boxH, MulDiv(10, dpi, 96), MulDiv(10, dpi, 96));
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(hPen);
    DeleteObject(hbrBg);

    RECT rcText = { boxX + padX, boxY + padY, boxX + boxW - padX, boxY + boxH - padY };
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(240, 244, 250));
    DrawTextW(hdc, m_toastText.c_str(), -1, &rcText, DT_CENTER | DT_VCENTER | DT_WORDBREAK | DT_NOPREFIX);

    SelectObject(hdc, oldFont);
    DeleteObject(hFont);
}
