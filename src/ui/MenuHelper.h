#pragma once

#include "Common.h"

class MenuHelper {
public:
    static HMENU CreateImageContextMenu(int dpi = 96);
    static void DestroyMenuBitmaps(HMENU hMenu);
};
