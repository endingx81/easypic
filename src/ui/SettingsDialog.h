#pragma once

#include "Common.h"

class SettingsDialog {
public:
    static INT_PTR Show(HWND hWndParent, AppConfig& config);
    static void LoadConfigFromRegistry(AppConfig& config);
    static void SaveConfigToRegistry(const AppConfig& config);

private:
    static INT_PTR CALLBACK DialogProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
    static void InitControls(HWND hDlg);
    static void ApplyExtensions(HWND hDlg);
    static void SaveOptions(HWND hDlg);

    static AppConfig* s_pConfig;
};

