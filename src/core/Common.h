#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <windowsx.h>
#include <wincodec.h>
#include <wincodecsdk.h>
#include <commctrl.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <propkey.h>
#include <propvarutil.h>
#include <dwmapi.h>
#include <uxtheme.h>

#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <thread>
#include <atomic>
#include <algorithm>
#include <cmath>

#include "resource.h"

inline void LogDebug(const wchar_t*, ...) {}

enum class ViewMode {
    FitWindow = 0,        // 화면 스마트 맞춤 (큰 이미지만 축소, 작은 이미지는 100% 원본 - 기본)
    FitWindowAlways = 1,  // 화면 크기에 맞추기 (모든 이미지 확대/축소 맞춤)
    ActualSize = 2,       // 100% 원본 크기
    FitWidth = 3,         // 창 너비 맞춤
    FitHeight = 4         // 창 높이 맞춤
};

enum class WheelAction {
    Navigate = 0,     // 휠로 이전/다음 사진 넘기기
    Zoom = 1          // 휠로 확대/축소
};

enum class BgTheme {
    DarkGray = 0,     // 기본 다크 그레이 (0x242424)
    DeepBlack = 1,    // 완전 블랙 (0x000000)
    LightGray = 2     // 라이트 그레이 (0xE0E0E0)
};

struct AppConfig {
    ViewMode defaultViewMode = ViewMode::FitWindow;
    WheelAction wheelAction = WheelAction::Navigate;
    BgTheme bgTheme = BgTheme::DarkGray;
    bool showOverlayInfo = false;
    bool smoothScaling = true;
    bool autoRotateExif = true; // 촬영 방향(EXIF Orientation)에 따른 자동 회전
    bool registerShellContextMenu = true; // 탐색기 우클릭 메뉴 등록 (설치 시 기본 적용)
};
