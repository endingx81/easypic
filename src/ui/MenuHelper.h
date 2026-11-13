#pragma once

#include "Common.h"

enum class MenuIconType {
    Prev,
    Next,
    FitWindow,
    ActualSize,
    FitWidth,
    FitHeight,
    Fullscreen,
    RotateCW,
    RotateCCW,
    FlipH,
    FlipV,
    Exif,
    Copy,
    Delete,
    Settings,
    Exit,
    Open
};

class MenuHelper {
public:
    static HBITMAP CreateMenuIcon(MenuIconType type, int size = 16);
    static HMENU CreateImageContextMenu(int dpi = 96);
    static void DestroyMenuBitmaps(HMENU hMenu);
};

