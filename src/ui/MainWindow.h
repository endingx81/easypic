#pragma once

#include "Common.h"
#include "ImageEngine.h"
#include "ExifManager.h"
#include "FileList.h"
#include "MenuHelper.h"

class MainWindow {
public:
    static MainWindow& Instance();

    bool Create(HINSTANCE hInstance, int nCmdShow);
    int Run();

    void OpenFile(const std::wstring& filePath);
    void NavigateNext();
    void NavigatePrev();
    void ReloadCurrentImage();

    HWND GetHWND() const { return m_hWnd; }

private:
    MainWindow();
    ~MainWindow();

    static LRESULT CALLBACK WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    // 이미지 로드 및 계산
    void LoadCurrentFile();
    void RecalculateLayout();
    void SetViewMode(ViewMode mode);
    void ToggleFullscreen();
    void ToggleOverlay();
    void ZoomAt(float newZoom, int mouseX, int mouseY);
    void RotateCW();
    void RotateCCW();
    void FlipH();
    void FlipV();
    void CopyToClipboard();
    void CopyPathToClipboard();

    // 렌더링
    void OnPaint(HDC hdc);
    void DrawTopLeftInfo(HDC hdc, const RECT& rcClient);
    void DrawTopToolbar(HDC hdc, const RECT& rcClient);
    void DrawBottomNavBar(HDC hdc, const RECT& rcClient);
    void DrawToast(HDC hdc, const RECT& rcClient);
    void RenderIconGrid(HDC hdcMem, const RECT& rcClient);

    HINSTANCE m_hInstance = nullptr;
    HWND m_hWnd = nullptr;

    AppConfig m_config;
    FileList m_fileList;

    std::shared_ptr<LoadedImage> m_currentImage;
    ViewMode m_viewMode = ViewMode::FitWindow;

    // 좌측 상단 통합 정보 오버레이 표시 (Tab 키 / 상단 정보 버튼)
    bool m_showOverlay = false;
    bool m_exifLoadedForCurrent = false;
    ExifData m_currentExif;

    // 회전 및 반전
    int m_rotationAngle = 0; // 0, 90, 180, 270
    bool m_flipH = false;
    bool m_flipV = false;

    // 줌 및 패닝
    float m_zoom = 1.0f;
    float m_fitZoom = 1.0f;
    int m_offsetX = 0;
    int m_offsetY = 0;

    // 마우스 드래그 패닝
    bool m_isDragging = false;
    POINT m_lastMousePos = { 0, 0 };

    // 상단 마우스 호버 컨트롤 툴바 (정보 및 표시 방식 조정)
    bool m_showTopToolbar = false;
    int m_hoverTopBtn = 0; // 0: 없음, 1: Fit, 2: 100%, 3: FitW, 4: FitH, 5: Full, 6: Exif
    RECT m_rcBtnFit = { 0, 0, 0, 0 };
    RECT m_rcBtn100 = { 0, 0, 0, 0 };
    RECT m_rcBtnFitW = { 0, 0, 0, 0 };
    RECT m_rcBtnFitH = { 0, 0, 0, 0 };
    RECT m_rcBtnFull = { 0, 0, 0, 0 };
    RECT m_rcBtnExif = { 0, 0, 0, 0 };

    // 하단 마우스 호버 네비게이션 컨트롤 및 탐색 트랙바
    bool m_showBottomNav = false;
    bool m_hoverPrevBtn = false;
    bool m_hoverNextBtn = false;
    RECT m_rcPrevBtn = { 0, 0, 0, 0 };
    RECT m_rcNextBtn = { 0, 0, 0, 0 };
    RECT m_rcTrackbar = { 0, 0, 0, 0 };
    RECT m_rcTrackThumb = { 0, 0, 0, 0 };
    bool m_hoverTrackbar = false;
    bool m_isDraggingTrackbar = false;
    bool m_mouseTracking = false;

    // 전체화면 상태
    bool m_isFullscreen = false;
    WINDOWPLACEMENT m_prevPlacement = { sizeof(WINDOWPLACEMENT) };
    DWORD m_prevStyle = 0;

    // 만화책 / 2페이지 양면 보기 모드
    bool m_comicTwoPage = false;
    bool m_comicRTL = true;        // 우 ➡️ 좌 읽기 (만화책 표준)
    bool m_comicCoverFirst = true; // 첫 장(표지) 1장 단독 보기
    bool m_comicSplitWide = true;  // 와이드(2페이지 합본) 가로 이미지 가운데 분할 표시
    std::shared_ptr<LoadedImage> m_secondImage;
    int m_secondIndex = -1;

    bool IsCurrentWideImage() const;
    void OpenFileDialog();
    void OpenFolderDialog();

    void GetVisibleIndices(int& outIdx1, int& outIdx2) const;
    void ToggleComicTwoPage();
    void SetComicRTL(bool rtl);
    void SetComicCoverFirst(bool coverFirst);
    void ToggleComicSplitWide();
    void RenderTwoPageSpread(HDC hdcMem, const RECT& rcClient);
    void RenderWideSplitSpread(HDC hdcMem, const RECT& rcClient);
    void UpdateTitleBar();

    // GIF 애니메이션 타이머
    UINT_PTR m_animTimerId = 0;

    // 클립보드 복사 등 알림 토스트
    void ShowToast(const std::wstring& text, UINT durationMs = 1800);
    std::wstring m_toastText;
    UINT_PTR m_toastTimerId = 0;

    // 빈 화면 중앙 로고 아이콘 캐시
    void EnsureEmptyLogoLoaded();
    HBITMAP m_hLogoBmp = nullptr;
    UINT m_logoW = 0;
    UINT m_logoH = 0;

    // 리사이즈 디바운스
    bool m_inSizeMove = false;
};

