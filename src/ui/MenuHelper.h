#pragma once

#include "Common.h"

class MenuHelper {
public:
    static HMENU CreateImageContextMenu(int dpi = 96, bool comicTwoPage = false, bool comicRTL = true, bool comicCover = true, bool comicSplitWide = true);
    static void DestroyMenuBitmaps(HMENU hMenu);
};
