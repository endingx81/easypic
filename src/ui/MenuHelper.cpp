#include "MenuHelper.h"

static HBITMAP CreateEmptyDIB(int size) {
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = size;
    bmi.bmiHeader.biHeight = size;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC hdcScreen = GetDC(nullptr);
    void* pBits = nullptr;
    HBITMAP hBmp = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, &pBits, nullptr, 0);
    ReleaseDC(nullptr, hdcScreen);

    if (hBmp && pBits) {
        // 투명 또는 기본 흰색/알파 초기화
        memset(pBits, 0, size * size * 4);
    }
    return hBmp;
}

HBITMAP MenuHelper::CreateMenuIcon(MenuIconType type, int size) {
    HBITMAP hBmp = CreateEmptyDIB(size);
    if (!hBmp) return nullptr;

    HDC hdcScreen = GetDC(nullptr);
    HDC hdcMem = CreateCompatibleDC(hdcScreen);
    HBITMAP hOldBmp = (HBITMAP)SelectObject(hdcMem, hBmp);

    // 안티에일리어싱 느낌을 위한 배경 설정
    // Windows 메뉴 배경색 (COLOR_MENU) 또는 투명
    COLORREF clrBg = GetSysColor(COLOR_MENU);
    HBRUSH hbrBg = CreateSolidBrush(clrBg);
    RECT rc = { 0, 0, size, size };
    FillRect(hdcMem, &rc, hbrBg);
    DeleteObject(hbrBg);

    SetBkMode(hdcMem, TRANSPARENT);

    // DPI에 따른 여백
    int m = size >= 20 ? 3 : 2;
    int s = size - m * 2;

    switch (type) {
    case MenuIconType::Prev: {
        // 파란색 왼쪽 화살표
        HBRUSH hbr = CreateSolidBrush(RGB(30, 144, 255));
        HPEN hpen = CreatePen(PS_SOLID, 1, RGB(0, 100, 200));
        HGDIOBJ oldBr = SelectObject(hdcMem, hbr);
        HGDIOBJ oldPen = SelectObject(hdcMem, hpen);
        POINT pts[3] = {
            { m + s - 1, m },
            { m, size / 2 },
            { m + s - 1, m + s }
        };
        Polygon(hdcMem, pts, 3);
        SelectObject(hdcMem, oldBr);
        SelectObject(hdcMem, oldPen);
        DeleteObject(hbr);
        DeleteObject(hpen);
        break;
    }
    case MenuIconType::Next: {
        // 파란색 오른쪽 화살표
        HBRUSH hbr = CreateSolidBrush(RGB(30, 144, 255));
        HPEN hpen = CreatePen(PS_SOLID, 1, RGB(0, 100, 200));
        HGDIOBJ oldBr = SelectObject(hdcMem, hbr);
        HGDIOBJ oldPen = SelectObject(hdcMem, hpen);
        POINT pts[3] = {
            { m, m },
            { m + s, size / 2 },
            { m, m + s }
        };
        Polygon(hdcMem, pts, 3);
        SelectObject(hdcMem, oldBr);
        SelectObject(hdcMem, oldPen);
        DeleteObject(hbr);
        DeleteObject(hpen);
        break;
    }
    case MenuIconType::FitWindow: {
        // 창 맞춤: 프레임 사각형과 내부 맞춤
        HPEN hpen = CreatePen(PS_SOLID, 2, RGB(0, 150, 136));
        HGDIOBJ oldPen = SelectObject(hdcMem, hpen);
        SelectObject(hdcMem, GetStockObject(NULL_BRUSH));
        Rectangle(hdcMem, m, m, m + s, m + s);
        SelectObject(hdcMem, oldPen);
        DeleteObject(hpen);

        HBRUSH hbr = CreateSolidBrush(RGB(0, 150, 136));
        RECT inner = { m + 3, m + 3, m + s - 3, m + s - 3 };
        FillRect(hdcMem, &inner, hbr);
        DeleteObject(hbr);
        break;
    }
    case MenuIconType::ActualSize: {
        // 원본 크기 1:1
        HFONT hFont = CreateFontW(size * 6 / 10, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        HGDIOBJ oldFont = SelectObject(hdcMem, hFont);
        SetTextColor(hdcMem, RGB(46, 125, 50));
        DrawTextW(hdcMem, L"1:1", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdcMem, oldFont);
        DeleteObject(hFont);
        break;
    }
    case MenuIconType::FitWidth: {
        // 가로 양방향 화살표 <->
        HPEN hpen = CreatePen(PS_SOLID, 2, RGB(142, 36, 170));
        HGDIOBJ oldPen = SelectObject(hdcMem, hpen);
        MoveToEx(hdcMem, m + 2, size / 2, nullptr);
        LineTo(hdcMem, m + s - 2, size / 2);
        // 좌우 화살표 팁
        MoveToEx(hdcMem, m + 5, size / 2 - 3, nullptr);
        LineTo(hdcMem, m + 2, size / 2);
        LineTo(hdcMem, m + 5, size / 2 + 3);

        MoveToEx(hdcMem, m + s - 5, size / 2 - 3, nullptr);
        LineTo(hdcMem, m + s - 2, size / 2);
        LineTo(hdcMem, m + s - 5, size / 2 + 3);
        SelectObject(hdcMem, oldPen);
        DeleteObject(hpen);
        break;
    }
    case MenuIconType::FitHeight: {
        // 세로 양방향 화살표
        HPEN hpen = CreatePen(PS_SOLID, 2, RGB(142, 36, 170));
        HGDIOBJ oldPen = SelectObject(hdcMem, hpen);
        MoveToEx(hdcMem, size / 2, m + 2, nullptr);
        LineTo(hdcMem, size / 2, m + s - 2);
        // 상하 화살표 팁
        MoveToEx(hdcMem, size / 2 - 3, m + 5, nullptr);
        LineTo(hdcMem, size / 2, m + 2);
        LineTo(hdcMem, size / 2 + 3, m + 5);

        MoveToEx(hdcMem, size / 2 - 3, m + s - 5, nullptr);
        LineTo(hdcMem, size / 2, m + s - 2);
        LineTo(hdcMem, size / 2 + 3, m + s - 5);
        SelectObject(hdcMem, oldPen);
        DeleteObject(hpen);
        break;
    }
    case MenuIconType::Fullscreen: {
        // 4각 모서리 확장 화살표
        HPEN hpen = CreatePen(PS_SOLID, 2, RGB(230, 81, 0));
        HGDIOBJ oldPen = SelectObject(hdcMem, hpen);
        // Top-Left
        MoveToEx(hdcMem, m + 4, m, nullptr);
        LineTo(hdcMem, m, m);
        LineTo(hdcMem, m, m + 4);
        // Top-Right
        MoveToEx(hdcMem, m + s - 4, m, nullptr);
        LineTo(hdcMem, m + s, m);
        LineTo(hdcMem, m + s, m + 4);
        // Bottom-Left
        MoveToEx(hdcMem, m + 4, m + s, nullptr);
        LineTo(hdcMem, m, m + s);
        LineTo(hdcMem, m, m + s - 4);
        // Bottom-Right
        MoveToEx(hdcMem, m + s - 4, m + s, nullptr);
        LineTo(hdcMem, m + s, m + s);
        LineTo(hdcMem, m + s, m + s - 4);
        SelectObject(hdcMem, oldPen);
        DeleteObject(hpen);
        break;
    }
    case MenuIconType::RotateCW: {
        // 시계방향 회전
        HPEN hpen = CreatePen(PS_SOLID, 2, RGB(0, 150, 136));
        HGDIOBJ oldPen = SelectObject(hdcMem, hpen);
        Arc(hdcMem, m, m, m + s, m + s, m + s / 2, m, m + s, m + s / 2);
        // 화살표 머리
        MoveToEx(hdcMem, m + s - 3, m + 1, nullptr);
        LineTo(hdcMem, m + s, m + s / 2);
        LineTo(hdcMem, m + s + 3, m + 1);
        SelectObject(hdcMem, oldPen);
        DeleteObject(hpen);
        break;
    }
    case MenuIconType::RotateCCW: {
        // 반시계방향 회전
        HPEN hpen = CreatePen(PS_SOLID, 2, RGB(0, 150, 136));
        HGDIOBJ oldPen = SelectObject(hdcMem, hpen);
        Arc(hdcMem, m, m, m + s, m + s, m, m + s / 2, m + s / 2, m);
        // 화살표 머리
        MoveToEx(hdcMem, m - 3, m + 1, nullptr);
        LineTo(hdcMem, m, m + s / 2);
        LineTo(hdcMem, m + 3, m + 1);
        SelectObject(hdcMem, oldPen);
        DeleteObject(hpen);
        break;
    }
    case MenuIconType::FlipH: {
        // 좌우 반전
        HBRUSH hbr1 = CreateSolidBrush(RGB(100, 149, 237));
        HBRUSH hbr2 = CreateSolidBrush(RGB(180, 205, 255));
        HGDIOBJ oldBr = SelectObject(hdcMem, hbr1);
        POINT p1[3] = { { size / 2 - 1, m }, { m, size / 2 }, { size / 2 - 1, m + s } };
        Polygon(hdcMem, p1, 3);
        SelectObject(hdcMem, hbr2);
        POINT p2[3] = { { size / 2 + 1, m }, { m + s, size / 2 }, { size / 2 + 1, m + s } };
        Polygon(hdcMem, p2, 3);
        SelectObject(hdcMem, oldBr);
        DeleteObject(hbr1);
        DeleteObject(hbr2);
        break;
    }
    case MenuIconType::FlipV: {
        // 상하 반전
        HBRUSH hbr1 = CreateSolidBrush(RGB(100, 149, 237));
        HBRUSH hbr2 = CreateSolidBrush(RGB(180, 205, 255));
        HGDIOBJ oldBr = SelectObject(hdcMem, hbr1);
        POINT p1[3] = { { m, size / 2 - 1 }, { size / 2, m }, { m + s, size / 2 - 1 } };
        Polygon(hdcMem, p1, 3);
        SelectObject(hdcMem, hbr2);
        POINT p2[3] = { { m, size / 2 + 1 }, { size / 2, m + s }, { m + s, size / 2 + 1 } };
        Polygon(hdcMem, p2, 3);
        SelectObject(hdcMem, oldBr);
        DeleteObject(hbr1);
        DeleteObject(hbr2);
        break;
    }
    case MenuIconType::Exif: {
        // 카메라 / 태그 아이콘 (골드 & 오렌지)
        HBRUSH hbr = CreateSolidBrush(RGB(245, 124, 0));
        HPEN hpen = CreatePen(PS_SOLID, 1, RGB(190, 80, 0));
        HGDIOBJ oldBr = SelectObject(hdcMem, hbr);
        HGDIOBJ oldPen = SelectObject(hdcMem, hpen);
        // 본체
        RoundRect(hdcMem, m, m + 3, m + s, m + s, 3, 3);
        // 상단 플래시 턱
        Rectangle(hdcMem, size / 2 - 3, m + 1, size / 2 + 3, m + 4);
        // 렌즈 원
        HBRUSH hbrLens = CreateSolidBrush(RGB(255, 255, 255));
        SelectObject(hdcMem, hbrLens);
        Ellipse(hdcMem, size / 2 - 3, size / 2 - 1, size / 2 + 3, size / 2 + 5);
        SelectObject(hdcMem, oldBr);
        SelectObject(hdcMem, oldPen);
        DeleteObject(hbr);
        DeleteObject(hpen);
        DeleteObject(hbrLens);
        break;
    }
    case MenuIconType::Copy: {
        // 두 장의 문서 복사 아이콘
        HBRUSH hbr1 = CreateSolidBrush(RGB(200, 200, 200));
        HPEN hpen = CreatePen(PS_SOLID, 1, RGB(120, 120, 120));
        HGDIOBJ oldBr = SelectObject(hdcMem, hbr1);
        HGDIOBJ oldPen = SelectObject(hdcMem, hpen);
        Rectangle(hdcMem, m + 3, m, m + s, m + s - 3);

        HBRUSH hbr2 = CreateSolidBrush(RGB(33, 150, 243));
        SelectObject(hdcMem, hbr2);
        Rectangle(hdcMem, m, m + 3, m + s - 3, m + s);

        SelectObject(hdcMem, oldBr);
        SelectObject(hdcMem, oldPen);
        DeleteObject(hbr1);
        DeleteObject(hbr2);
        DeleteObject(hpen);
        break;
    }
    case MenuIconType::Delete: {
        // 빨간색 휴지통
        HBRUSH hbr = CreateSolidBrush(RGB(229, 57, 53));
        HPEN hpen = CreatePen(PS_SOLID, 1, RGB(180, 20, 20));
        HGDIOBJ oldBr = SelectObject(hdcMem, hbr);
        HGDIOBJ oldPen = SelectObject(hdcMem, hpen);
        // 몸통
        Rectangle(hdcMem, m + 2, m + 4, m + s - 2, m + s);
        // 뚜껑
        Rectangle(hdcMem, m, m + 1, m + s, m + 3);
        SelectObject(hdcMem, oldBr);
        SelectObject(hdcMem, oldPen);
        DeleteObject(hbr);
        DeleteObject(hpen);
        break;
    }
    case MenuIconType::Settings: {
        // 톱니바퀴
        HBRUSH hbr = CreateSolidBrush(RGB(117, 117, 117));
        HPEN hpen = CreatePen(PS_SOLID, 1, RGB(70, 70, 70));
        HGDIOBJ oldBr = SelectObject(hdcMem, hbr);
        HGDIOBJ oldPen = SelectObject(hdcMem, hpen);
        Ellipse(hdcMem, m, m, m + s, m + s);
        HBRUSH hbrHole = CreateSolidBrush(clrBg);
        SelectObject(hdcMem, hbrHole);
        Ellipse(hdcMem, size / 2 - 2, size / 2 - 2, size / 2 + 3, size / 2 + 3);
        SelectObject(hdcMem, oldBr);
        SelectObject(hdcMem, oldPen);
        DeleteObject(hbr);
        DeleteObject(hpen);
        DeleteObject(hbrHole);
        break;
    }
    case MenuIconType::Exit: {
        // 빨간색 X 닫기 아이콘
        HPEN hpen = CreatePen(PS_SOLID, 2, RGB(211, 47, 47));
        HGDIOBJ oldPen = SelectObject(hdcMem, hpen);
        MoveToEx(hdcMem, m + 1, m + 1, nullptr);
        LineTo(hdcMem, m + s - 1, m + s - 1);
        MoveToEx(hdcMem, m + s - 1, m + 1, nullptr);
        LineTo(hdcMem, m + 1, m + s - 1);
        SelectObject(hdcMem, oldPen);
        DeleteObject(hpen);
        break;
    }
    case MenuIconType::Open: {
        // 열기 폴더
        HBRUSH hbr = CreateSolidBrush(RGB(255, 179, 0));
        HPEN hpen = CreatePen(PS_SOLID, 1, RGB(215, 140, 0));
        HGDIOBJ oldBr = SelectObject(hdcMem, hbr);
        HGDIOBJ oldPen = SelectObject(hdcMem, hpen);
        Rectangle(hdcMem, m, m + 3, m + s, m + s);
        Rectangle(hdcMem, m, m + 1, m + s / 2, m + 4);
        SelectObject(hdcMem, oldBr);
        SelectObject(hdcMem, oldPen);
        DeleteObject(hbr);
        DeleteObject(hpen);
        break;
    }
    }

    SelectObject(hdcMem, hOldBmp);
    DeleteDC(hdcMem);
    ReleaseDC(nullptr, hdcScreen);

    return hBmp;
}

static void AddMenuItemWithBitmap(HMENU hMenu, UINT id, LPCWSTR text, HBITMAP hBmp) {
    MENUITEMINFOW mii = { sizeof(MENUITEMINFOW) };
    mii.fMask = MIIM_ID | MIIM_STRING | MIIM_FTYPE;
    mii.fType = MFT_STRING;
    mii.wID = id;
    mii.dwTypeData = (LPWSTR)text;

    if (hBmp) {
        mii.fMask |= MIIM_BITMAP;
        mii.hbmpItem = hBmp;
    }

    InsertMenuItemW(hMenu, GetMenuItemCount(hMenu), TRUE, &mii);
}

HMENU MenuHelper::CreateImageContextMenu(int dpi) {
    int iconSize = MulDiv(16, dpi, 96);
    if (iconSize < 16) iconSize = 16;

    HMENU hMenu = CreatePopupMenu();

    // 1. 네비게이션
    AddMenuItemWithBitmap(hMenu, IDM_PREV_IMAGE, L"이전 이미지 (&P)\tLeft / PageUp", CreateMenuIcon(MenuIconType::Prev, iconSize));
    AddMenuItemWithBitmap(hMenu, IDM_NEXT_IMAGE, L"다음 이미지 (&N)\tRight / PageDown", CreateMenuIcon(MenuIconType::Next, iconSize));
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    // 2. 크기 및 보기 모드 서브메뉴
    HMENU hViewSub = CreatePopupMenu();
    AddMenuItemWithBitmap(hViewSub, IDM_VIEW_FIT, L"화면 스마트 맞춤 (작은 이미지는 100%) (&F)\t1", CreateMenuIcon(MenuIconType::FitWindow, iconSize));
    AddMenuItemWithBitmap(hViewSub, IDM_VIEW_FIT_ALWAYS, L"화면 크기에 꽉 채우기 (확대/축소 모두) (&S)", CreateMenuIcon(MenuIconType::FitWindow, iconSize));
    AddMenuItemWithBitmap(hViewSub, IDM_VIEW_100, L"원본 크기 (100%) (&A)\t2", CreateMenuIcon(MenuIconType::ActualSize, iconSize));
    AddMenuItemWithBitmap(hViewSub, IDM_VIEW_FIT_WIDTH, L"창 너비 맞춤 (&W)\t3", CreateMenuIcon(MenuIconType::FitWidth, iconSize));
    AddMenuItemWithBitmap(hViewSub, IDM_VIEW_FIT_HEIGHT, L"창 높이 맞춤 (&H)\t4", CreateMenuIcon(MenuIconType::FitHeight, iconSize));
    AppendMenuW(hViewSub, MF_SEPARATOR, 0, nullptr);
    AddMenuItemWithBitmap(hViewSub, IDM_VIEW_FULLSCREEN, L"전체화면 전환 (&U)\tF11", CreateMenuIcon(MenuIconType::Fullscreen, iconSize));

    MENUITEMINFOW miiView = { sizeof(MENUITEMINFOW) };
    miiView.fMask = MIIM_SUBMENU | MIIM_STRING | MIIM_BITMAP;
    miiView.hSubMenu = hViewSub;
    miiView.dwTypeData = (LPWSTR)L"크기 및 보기 모드 (&V)";
    miiView.hbmpItem = CreateMenuIcon(MenuIconType::FitWindow, iconSize);
    InsertMenuItemW(hMenu, GetMenuItemCount(hMenu), TRUE, &miiView);

    // 3. 회전 및 반전 서브메뉴
    HMENU hRotateSub = CreatePopupMenu();
    AddMenuItemWithBitmap(hRotateSub, IDM_ROTATE_CW, L"시계방향 90° 회전 (&R)\tCtrl+R", CreateMenuIcon(MenuIconType::RotateCW, iconSize));
    AddMenuItemWithBitmap(hRotateSub, IDM_ROTATE_CCW, L"반시계방향 90° 회전 (&L)\tCtrl+L", CreateMenuIcon(MenuIconType::RotateCCW, iconSize));
    AppendMenuW(hRotateSub, MF_SEPARATOR, 0, nullptr);
    AddMenuItemWithBitmap(hRotateSub, IDM_FLIP_H, L"좌우 반전 (&H)\tCtrl+H", CreateMenuIcon(MenuIconType::FlipH, iconSize));
    AddMenuItemWithBitmap(hRotateSub, IDM_FLIP_V, L"상하 반전 (&V)\tCtrl+V", CreateMenuIcon(MenuIconType::FlipV, iconSize));

    MENUITEMINFOW miiRot = { sizeof(MENUITEMINFOW) };
    miiRot.fMask = MIIM_SUBMENU | MIIM_STRING | MIIM_BITMAP;
    miiRot.hSubMenu = hRotateSub;
    miiRot.dwTypeData = (LPWSTR)L"회전 및 반전 (&R)";
    miiRot.hbmpItem = CreateMenuIcon(MenuIconType::RotateCW, iconSize);
    InsertMenuItemW(hMenu, GetMenuItemCount(hMenu), TRUE, &miiRot);

    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    // 4. EXIF 태그 확인 및 수정
    AddMenuItemWithBitmap(hMenu, IDM_EXIF_VIEW, L"EXIF 태그 메타데이터 확인 / 수정 (&E)\tT / I", CreateMenuIcon(MenuIconType::Exif, iconSize));

    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    // 5. 파일 작업
    AddMenuItemWithBitmap(hMenu, IDM_FILE_OPEN, L"다른 이미지 열기 (&O)...\tCtrl+O", CreateMenuIcon(MenuIconType::Open, iconSize));
    AddMenuItemWithBitmap(hMenu, IDM_FILE_COPY, L"이미지 클립보드 복사 (&C)\tCtrl+C", CreateMenuIcon(MenuIconType::Copy, iconSize));
    AddMenuItemWithBitmap(hMenu, IDM_FILE_DELETE, L"휴지통으로 삭제 (&D)\tDelete", CreateMenuIcon(MenuIconType::Delete, iconSize));

    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    // 6. 설정 및 종료
    AddMenuItemWithBitmap(hMenu, IDM_SETTINGS, L"환경설정 (확장자 연결 / 동작) (&S)...", CreateMenuIcon(MenuIconType::Settings, iconSize));
    AddMenuItemWithBitmap(hMenu, IDM_EXIT, L"종료 (&X)\tEsc", CreateMenuIcon(MenuIconType::Exit, iconSize));

    return hMenu;
}

void MenuHelper::DestroyMenuBitmaps(HMENU hMenu) {
    if (!hMenu) return;
    int count = GetMenuItemCount(hMenu);
    for (int i = 0; i < count; ++i) {
        MENUITEMINFOW mii = { sizeof(MENUITEMINFOW) };
        mii.fMask = MIIM_BITMAP | MIIM_SUBMENU;
        if (GetMenuItemInfoW(hMenu, i, TRUE, &mii)) {
            if (mii.hbmpItem && mii.hbmpItem != HBMMENU_CALLBACK) {
                DeleteObject(mii.hbmpItem);
            }
            if (mii.hSubMenu) {
                DestroyMenuBitmaps(mii.hSubMenu);
            }
        }
    }
}

