#pragma once

#include "Common.h"
#include "ExifManager.h"

class ExifDialog {
public:
    static void Show(HWND hWndParent, const std::wstring& filePath);
    static void UpdatePath(const std::wstring& filePath);
    static bool IsOpen();
    static void Close();

private:
    static INT_PTR CALLBACK DialogProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
    static void InitListView(HWND hDlg);
    static void LoadData(HWND hDlg);
    static void SaveData(HWND hDlg);

    static HWND s_hDlg;
    static HWND s_hWndParent;
    static std::wstring s_currentPath;
    static ExifData s_exifData;
};
