#pragma once

#include "Common.h"
#include <commctrl.h>
#include <string>
#include <vector>
#include <memory>
#include <atomic>
#include <thread>

struct BatchItem {
    std::wstring filePath;
    std::wstring fileName;
    UINT origW = 0;
    UINT origH = 0;
    ULONGLONG fileSize = 0;
    std::wstring status = L"대기 중";
};

enum class BatchResizeMode {
    Percent = 0,
    ExactPixels = 1,
    Axis = 2
};

enum class BatchAxisType {
    Width = 0,     // 너비(Width) 기준
    Height = 1,    // 높이(Height) 기준
    LongEdge = 2,  // 긴 축(Long edge) 기준
    ShortEdge = 3  // 짧은 축(Short edge) 기준
};

enum class BatchFormat {
    Original = 0,
    JPG = 1,
    PNG = 2,
    BMP = 3,
    TIFF = 4
};

struct BatchOptions {
    bool enableResize = false;
    BatchResizeMode resizeMode = BatchResizeMode::Percent;
    int percent = 50;
    int exactW = 1920;
    int exactH = 1080;
    bool keepAspect = true;

    BatchAxisType axisType = BatchAxisType::Width;
    int axisPixels = 1920;

    int rotation = 0; // 0, 90, 180, 270
    bool flipH = false;
    bool flipV = false;

    BatchFormat format = BatchFormat::Original;
    int jpegQuality = 90; // 1~100

    bool sameFolder = true;
    std::wstring customFolder;

    int namingRule = 0; // 0: 원본 유지, 1: 접두사, 2: 접미사, 3: 일련번호
    std::wstring prefix = L"edit_";
    std::wstring suffix = L"_resized";
    std::wstring seqBase = L"사진_";
};

class ImageBatchDialog {
public:
    static void Show(HWND hWndOwner, const std::wstring& currentPath);

private:
    ImageBatchDialog();
    ~ImageBatchDialog();

    bool Create(HWND hWndOwner, const std::wstring& currentPath);
    static LRESULT CALLBACK StaticWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void InitControls();
    void UpdateLayout(int width, int height);
    void AddFilesToList(const std::vector<std::wstring>& files);
    void AddFolderToList(const std::wstring& folder);
    void RemoveSelectedItems();
    void ClearList();

    void ReadOptionsFromUI();
    void UpdateOptionControlsEnableState();
    void UpdatePreview();
    void RenderPreview(HDC hdc);
    void RenderSinglePreview(HDC hdc, const RECT& rc, const wchar_t* title, HBITMAP hBmp, const std::wstring& subInfo);

    void StartConversion(bool selectedOnly);
    void ConversionWorker(bool selectedOnly, BatchOptions opts, std::vector<BatchItem> items);

    bool ProcessSingleItem(const BatchItem& item, const BatchOptions& opts, int seqIndex, std::wstring& outMsg);

    HWND m_hWndOwner = nullptr;
    HWND m_hWnd = nullptr;
    HFONT m_hFont = nullptr;
    HFONT m_hFontBold = nullptr;
    HFONT m_hFontTitle = nullptr;

    // Controls
    HWND m_hListView = nullptr;
    HWND m_hBtnAddFile = nullptr;
    HWND m_hBtnAddFolder = nullptr;
    HWND m_hBtnDel = nullptr;
    HWND m_hBtnClear = nullptr;

    HWND m_hChkResize = nullptr;
    HWND m_hRadPct = nullptr;
    HWND m_hRadExact = nullptr;
    HWND m_hRadAxis = nullptr;
    HWND m_hEdtPct = nullptr;
    HWND m_hEdtWidth = nullptr;
    HWND m_hEdtHeight = nullptr;
    HWND m_hChkAspect = nullptr;
    HWND m_hCmbAxis = nullptr;
    HWND m_hEdtAxis = nullptr;

    HWND m_hCmbRotate = nullptr;
    HWND m_hChkFlipH = nullptr;
    HWND m_hChkFlipV = nullptr;

    HWND m_hCmbFormat = nullptr;
    HWND m_hEdtQuality = nullptr;

    HWND m_hRadDestSame = nullptr;
    HWND m_hRadDestCustom = nullptr;
    HWND m_hEdtDestPath = nullptr;
    HWND m_hBtnDestBrowse = nullptr;

    HWND m_hRadNameOrig = nullptr;
    HWND m_hRadNamePrefix = nullptr;
    HWND m_hRadNameSuffix = nullptr;
    HWND m_hRadNameSeq = nullptr;
    HWND m_hEdtPrefix = nullptr;
    HWND m_hEdtSuffix = nullptr;
    HWND m_hEdtSeqBase = nullptr;

    HWND m_hProgressBar = nullptr;
    HWND m_hLblStatus = nullptr;
    HWND m_hBtnConvertSel = nullptr;
    HWND m_hBtnConvertAll = nullptr;
    HWND m_hBtnClose = nullptr;

    RECT m_rcPreviewOrig = { 0, 0, 0, 0 };
    RECT m_rcPreviewNew = { 0, 0, 0, 0 };

    std::vector<BatchItem> m_items;
    BatchOptions m_options;

    int m_selectedItemIndex = -1;
    HBITMAP m_hPreviewOrigBmp = nullptr;
    HBITMAP m_hPreviewNewBmp = nullptr;
    UINT m_prevOrigW = 0, m_prevOrigH = 0;
    UINT m_prevNewW = 0, m_prevNewH = 0;
    bool m_prevHasAlpha = false;

    bool m_isUpdatingAspect = false; // 가로세로 비율 유지 양방향 연동 루프 방지 가드

    std::atomic<bool> m_isConverting{ false };
    std::thread m_workerThread;
    std::wstring m_lastOutDir;
};
