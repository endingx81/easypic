#pragma once

#include "Common.h"
#include <commctrl.h>
#include <string>

// clearMax v1.46 확정 디자인 기준 (2027-01-01 사용자 지시)
// 흰 배경, 본문 #1F2937, 보조 #6B7280, 네모 모서리(반경 0), 그림자 없음,
// 흰 카드 + 옅은 테두리, 주요 버튼 파랑, 일반 버튼 흰색 + 옅은 테두리,
// 체크박스 파랑, 탭은 선택 볼드 + '|' 구분선(배경 없음),
// 리스트/입력칸 흰색, 콤보/스크롤/헤더 #F4F5F7.
namespace EasyPicTheme {

inline constexpr COLORREF kText = RGB(31, 41, 55);        // #1F2937
inline constexpr COLORREF kSub = RGB(107, 114, 128);      // #6B7280
inline constexpr COLORREF kBorder = RGB(216, 220, 226);   // #D8DCE2
inline constexpr COLORREF kCardBorder = RGB(229, 231, 235); // #E5E7EB
inline constexpr COLORREF kBlue = RGB(37, 99, 235);       // #2563EB
inline constexpr COLORREF kBlueHover = RGB(29, 78, 216);  // #1D4ED8
inline constexpr COLORREF kLightGray = RGB(244, 245, 247); // #F4F5F7
inline constexpr COLORREF kHoverBg = RGB(243, 244, 246);  // #F3F4F6
inline constexpr COLORREF kDisabledText = RGB(156, 163, 175); // #9CA3AF
inline constexpr COLORREF kWhite = RGB(255, 255, 255);

inline HBRUSH WhiteBrush() {
    static HBRUSH h = CreateSolidBrush(kWhite);
    return h;
}
inline HBRUSH LightGrayBrush() {
    static HBRUSH h = CreateSolidBrush(kLightGray);
    return h;
}

inline UINT Dpi(HWND hWnd) {
    UINT dpi = GetDpiForWindow(hWnd);
    return dpi ? dpi : 96;
}
inline int Scale(HWND hWnd, int v) { return MulDiv(v, (int)Dpi(hWnd), 96); }

inline void FillSquare(HDC hdc, const RECT& rc, COLORREF fill, COLORREF border) {
    HBRUSH hbr = CreateSolidBrush(fill);
    HPEN hPen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ oldBr = SelectObject(hdc, hbr);
    HGDIOBJ oldPen = SelectObject(hdc, hPen);
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(hPen);
    DeleteObject(hbr);
}

inline HFONT FontVariant(HWND hWnd, int weight) {
    HFONT hFont = (HFONT)SendMessageW(hWnd, WM_GETFONT, 0, 0);
    if (!hFont) hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    LOGFONTW lf = {};
    if (!GetObjectW(hFont, sizeof(lf), &lf)) return nullptr;
    lf.lfWeight = weight;
    return CreateFontIndirectW(&lf);
}

inline std::wstring WindowText(HWND hWnd) {
    int len = GetWindowTextLengthW(hWnd);
    std::wstring s(len + 1, L'\0');
    int got = GetWindowTextW(hWnd, s.data(), len + 1);
    s.resize(got > 0 ? got : 0);
    return s;
}

// 타이틀바 흰색 + 본문색 글자
inline void StyleCaption(HWND hWnd) {
    BOOL darkMode = FALSE;
    DwmSetWindowAttribute(hWnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    COLORREF caption = kWhite;
    COLORREF text = kText;
    DwmSetWindowAttribute(hWnd, 35 /*DWMWA_CAPTION_COLOR*/, &caption, sizeof(caption));
    DwmSetWindowAttribute(hWnd, 36 /*DWMWA_TEXT_COLOR*/, &text, sizeof(text));
}

// WM_CTLCOLOR* 공통 처리. 처리했으면 브러시 반환, 아니면 nullptr.
inline HBRUSH HandleCtlColor(UINT uMsg, WPARAM wParam, LPARAM lParam) {
    HDC hdc = (HDC)wParam;
    HWND hCtrl = (HWND)lParam;
    switch (uMsg) {
    case WM_CTLCOLORDLG:
        return WhiteBrush();
    case WM_CTLCOLORSTATIC: {
        int id = hCtrl ? GetDlgCtrlID(hCtrl) : 0;
        bool hint = (id == IDC_LBL_SHELL_HINT || id == IDC_BATCH_LBL_STATUS);
        SetTextColor(hdc, (hCtrl && !IsWindowEnabled(hCtrl)) ? kDisabledText : (hint ? kSub : kText));
        SetBkColor(hdc, kWhite);
        return WhiteBrush();
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        bool enabled = !hCtrl || IsWindowEnabled(hCtrl);
        SetTextColor(hdc, enabled ? kText : kDisabledText);
        SetBkColor(hdc, enabled ? kWhite : kLightGray);
        return enabled ? WhiteBrush() : LightGrayBrush();
    }
    case WM_CTLCOLORBTN:
        SetTextColor(hdc, kText);
        SetBkColor(hdc, kWhite);
        return WhiteBrush();
    case WM_CTLCOLORSCROLLBAR:
        return LightGrayBrush();
    }
    return nullptr;
}

enum class Kind { Push, Check, Radio, Group, Combo, Edit, ListView, Header, Tab, Dialog };

struct State {
    Kind kind;
    bool hover = false;
    bool tracking = false;
};

inline void DrawPush(HWND hWnd, HDC hdc, const RECT& rc, const State* st) {
    LONG style = GetWindowLongW(hWnd, GWL_STYLE);
    bool primary = (style & BS_TYPEMASK) == BS_DEFPUSHBUTTON;
    bool enabled = IsWindowEnabled(hWnd) != FALSE;
    bool pushed = (SendMessageW(hWnd, BM_GETSTATE, 0, 0) & BST_PUSHED) != 0;
    bool focused = GetFocus() == hWnd;

    COLORREF fill, border, text;
    if (!enabled) {
        fill = kLightGray; border = kCardBorder; text = kDisabledText;
    } else if (primary) {
        fill = pushed ? kBlueHover : (st->hover ? kBlueHover : kBlue);
        border = fill; text = kWhite;
    } else {
        fill = pushed ? kHoverBg : (st->hover ? kHoverBg : kWhite);
        border = focused ? kBlue : kBorder;
        text = kText;
    }
    FillSquare(hdc, rc, fill, border);

    HFONT hFont = FontVariant(hWnd, primary ? FW_BOLD : FW_NORMAL);
    HGDIOBJ oldFont = hFont ? SelectObject(hdc, hFont) : nullptr;
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, text);
    std::wstring s = WindowText(hWnd);
    RECT rcText = rc;
    DrawTextW(hdc, s.c_str(), -1, &rcText,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (oldFont) SelectObject(hdc, oldFont);
    if (hFont) DeleteObject(hFont);
}

inline void DrawCheckRadio(HWND hWnd, HDC hdc, const RECT& rc, const State* st, bool radio) {
    FillRect(hdc, &rc, WhiteBrush());
    bool enabled = IsWindowEnabled(hWnd) != FALSE;
    LRESULT state = SendMessageW(hWnd, BM_GETCHECK, 0, 0);
    bool checked = state == BST_CHECKED || state == BST_INDETERMINATE;
    int box = Scale(hWnd, 16);
    int boxY = rc.top + ((rc.bottom - rc.top) - box) / 2;
    RECT rcBox = { rc.left + 1, boxY, rc.left + 1 + box, boxY + box };

    if (radio) {
        COLORREF border = !enabled ? kBorder : (checked ? kBlue : (st->hover ? kSub : kBorder));
        HBRUSH hbr = CreateSolidBrush(kWhite);
        HPEN hPen = CreatePen(PS_SOLID, Scale(hWnd, 1) > 1 ? 2 : 1, border);
        HGDIOBJ oldBr = SelectObject(hdc, hbr);
        HGDIOBJ oldPen = SelectObject(hdc, hPen);
        Ellipse(hdc, rcBox.left, rcBox.top, rcBox.right, rcBox.bottom);
        if (checked) {
            int inset = Scale(hWnd, 4);
            HBRUSH hbrDot = CreateSolidBrush(enabled ? kBlue : kDisabledText);
            HPEN hPenDot = CreatePen(PS_SOLID, 1, enabled ? kBlue : kDisabledText);
            SelectObject(hdc, hbrDot);
            SelectObject(hdc, hPenDot);
            Ellipse(hdc, rcBox.left + inset, rcBox.top + inset,
                    rcBox.right - inset, rcBox.bottom - inset);
            SelectObject(hdc, oldPen);
            SelectObject(hdc, oldBr);
            DeleteObject(hPenDot);
            DeleteObject(hbrDot);
        } else {
            SelectObject(hdc, oldPen);
            SelectObject(hdc, oldBr);
        }
        DeleteObject(hPen);
        DeleteObject(hbr);
    } else {
        if (checked) {
            FillSquare(hdc, rcBox, enabled ? kBlue : kDisabledText,
                       enabled ? kBlue : kDisabledText);
            // Check mark: Windows glyph (Segoe MDL2 Assets
            // CheckMark U+E73E), not a hand-drawn polyline.
            HFONT glyphFont = CreateFontW(-box, 0, 0, 0, FW_NORMAL,
                                          FALSE, FALSE, FALSE,
                                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                          CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                          DEFAULT_PITCH | FF_DONTCARE,
                                          L"Segoe MDL2 Assets");
            if (glyphFont) {
                HGDIOBJ oldFont = SelectObject(hdc, glyphFont);
                int oldBk = SetBkMode(hdc, TRANSPARENT);
                COLORREF oldColor = SetTextColor(hdc, kWhite);
                const wchar_t* glyph = state == BST_CHECKED
                    ? L"\uE73E" : L"\uE73C";
                RECT glyphRc = rcBox;
                DrawTextW(hdc, glyph, 1, &glyphRc,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SetTextColor(hdc, oldColor);
                SetBkMode(hdc, oldBk);
                SelectObject(hdc, oldFont);
                DeleteObject(glyphFont);
            }
        } else {
            FillSquare(hdc, rcBox, kWhite, st->hover && enabled ? kSub : kBorder);
        }
    }

    HFONT hFont = FontVariant(hWnd, FW_NORMAL);
    HGDIOBJ oldFont = hFont ? SelectObject(hdc, hFont) : nullptr;
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, enabled ? kText : kDisabledText);
    RECT rcText = { rcBox.right + Scale(hWnd, 6), rc.top, rc.right, rc.bottom };
    std::wstring s = WindowText(hWnd);
    DrawTextW(hdc, s.c_str(), -1, &rcText, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    if (oldFont) SelectObject(hdc, oldFont);
    if (hFont) DeleteObject(hFont);
}

inline void DrawGroup(HWND hWnd, HDC hdc, const RECT& rc) {
    // 자식 컨트롤 영역은 제외해 덮지 않는다 (깜빡임/잔상 방지)
    HWND hParent = GetParent(hWnd);
    RECT rcWin = {};
    GetWindowRect(hWnd, &rcWin);
    if (hParent) {
        for (HWND hChild = GetWindow(hParent, GW_CHILD); hChild;
             hChild = GetWindow(hChild, GW_HWNDNEXT)) {
            if (hChild == hWnd || !IsWindowVisible(hChild)) continue;
            RECT rcChild = {};
            GetWindowRect(hChild, &rcChild);
            RECT rcInter = {};
            if (IntersectRect(&rcInter, &rcWin, &rcChild)) {
                ExcludeClipRect(hdc, rcInter.left - rcWin.left, rcInter.top - rcWin.top,
                                rcInter.right - rcWin.left, rcInter.bottom - rcWin.top);
            }
        }
    }

    FillRect(hdc, &rc, WhiteBrush());

    HFONT hFont = FontVariant(hWnd, FW_SEMIBOLD);
    HGDIOBJ oldFont = hFont ? SelectObject(hdc, hFont) : nullptr;
    TEXTMETRICW tm = {};
    GetTextMetricsW(hdc, &tm);
    int titleH = tm.tmHeight;
    std::wstring s = WindowText(hWnd);
    SIZE sz = {};
    GetTextExtentPoint32W(hdc, s.c_str(), (int)s.length(), &sz);

    RECT rcCard = { rc.left, rc.top + titleH / 2, rc.right, rc.bottom };
    FillSquare(hdc, rcCard, kWhite, kCardBorder);

    int pad = Scale(hWnd, 4);
    RECT rcTitle = { rc.left + Scale(hWnd, 8), rc.top,
                     rc.left + Scale(hWnd, 8) + sz.cx + pad * 2, rc.top + titleH };
    FillRect(hdc, &rcTitle, WhiteBrush());
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, kSub);
    RECT rcText = { rcTitle.left + pad, rc.top, rcTitle.right, rc.top + titleH };
    DrawTextW(hdc, s.c_str(), -1, &rcText, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (oldFont) SelectObject(hdc, oldFont);
    if (hFont) DeleteObject(hFont);
}

inline void DrawCombo(HWND hWnd, HDC hdc, const RECT& rc, const State* st) {
    bool enabled = IsWindowEnabled(hWnd) != FALSE;
    bool focused = GetFocus() == hWnd;
    COLORREF fill = enabled ? kLightGray : kWhite;
    COLORREF border = focused ? kBlue : (st->hover && enabled ? kSub : kBorder);
    FillSquare(hdc, rc, fill, border);

    int sel = (int)SendMessageW(hWnd, CB_GETCURSEL, 0, 0);
    std::wstring s;
    if (sel >= 0) {
        int len = (int)SendMessageW(hWnd, CB_GETLBTEXTLEN, sel, 0);
        if (len > 0) {
            s.assign(len + 1, L'\0');
            SendMessageW(hWnd, CB_GETLBTEXT, sel, (LPARAM)s.data());
            s.resize(len);
        }
    }
    int arrowW = Scale(hWnd, 22);
    HFONT hFont = FontVariant(hWnd, FW_NORMAL);
    HGDIOBJ oldFont = hFont ? SelectObject(hdc, hFont) : nullptr;
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, enabled ? kText : kDisabledText);
    RECT rcText = { rc.left + Scale(hWnd, 8), rc.top, rc.right - arrowW, rc.bottom };
    DrawTextW(hdc, s.c_str(), -1, &rcText,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (oldFont) SelectObject(hdc, oldFont);
    if (hFont) DeleteObject(hFont);

    // 아래 화살표 (꺾쇠)
    int cx = rc.right - arrowW / 2;
    int cy = (rc.top + rc.bottom) / 2;
    int aw = Scale(hWnd, 5);
    int ah = Scale(hWnd, 3);
    HPEN hPen = CreatePen(PS_SOLID, Scale(hWnd, 1) > 1 ? 2 : 1,
                          enabled ? kSub : kDisabledText);
    HGDIOBJ oldPen = SelectObject(hdc, hPen);
    MoveToEx(hdc, cx - aw, cy - ah, nullptr);
    LineTo(hdc, cx, cy + ah);
    LineTo(hdc, cx + aw, cy - ah);
    SelectObject(hdc, oldPen);
    DeleteObject(hPen);
}

inline void DrawBorderOverlay(HWND hWnd, HDC hdc, const RECT& rc) {
    bool focused = GetFocus() == hWnd;
    HPEN hPen = CreatePen(PS_SOLID, 1, focused ? kBlue : kBorder);
    HGDIOBJ oldPen = SelectObject(hdc, hPen);
    HGDIOBJ oldBr = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(hPen);
}

inline void DrawHeader(HWND hWnd, HDC hdc, const RECT& rc) {
    FillRect(hdc, &rc, LightGrayBrush());
    int count = (int)SendMessageW(hWnd, HDM_GETITEMCOUNT, 0, 0);
    HFONT hFont = FontVariant(hWnd, FW_SEMIBOLD);
    HGDIOBJ oldFont = hFont ? SelectObject(hdc, hFont) : nullptr;
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, kSub);
    for (int i = 0; i < count; ++i) {
        RECT rcItem = {};
        if (!SendMessageW(hWnd, HDM_GETITEMRECT, i, (LPARAM)&rcItem)) continue;
        wchar_t buf[128] = {};
        HDITEMW hdi = {};
        hdi.mask = HDI_TEXT;
        hdi.pszText = buf;
        hdi.cchTextMax = 128;
        SendMessageW(hWnd, HDM_GETITEMW, i, (LPARAM)&hdi);
        RECT rcText = { rcItem.left + Scale(hWnd, 6), rcItem.top,
                        rcItem.right - Scale(hWnd, 4), rcItem.bottom };
        DrawTextW(hdc, buf, -1, &rcText,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        HPEN hPen = CreatePen(PS_SOLID, 1, kCardBorder);
        HGDIOBJ oldPen = SelectObject(hdc, hPen);
        MoveToEx(hdc, rcItem.right - 1, rcItem.top, nullptr);
        LineTo(hdc, rcItem.right - 1, rcItem.bottom);
        SelectObject(hdc, oldPen);
        DeleteObject(hPen);
    }
    HPEN hPen = CreatePen(PS_SOLID, 1, kCardBorder);
    HGDIOBJ oldPen = SelectObject(hdc, hPen);
    MoveToEx(hdc, rc.left, rc.bottom - 1, nullptr);
    LineTo(hdc, rc.right, rc.bottom - 1);
    SelectObject(hdc, oldPen);
    DeleteObject(hPen);
    if (oldFont) SelectObject(hdc, oldFont);
    if (hFont) DeleteObject(hFont);
}

inline void DrawTab(HWND hWnd, HDC hdc, const RECT& rc) {
    // 탭 페이지(자식 다이얼로그) 영역은 제외해 덮지 않는다
    HWND hParent = GetParent(hWnd);
    RECT rcWin = {};
    GetWindowRect(hWnd, &rcWin);
    if (hParent) {
        for (HWND hChild = GetWindow(hParent, GW_CHILD); hChild;
             hChild = GetWindow(hChild, GW_HWNDNEXT)) {
            if (hChild == hWnd || !IsWindowVisible(hChild)) continue;
            RECT rcChild = {};
            GetWindowRect(hChild, &rcChild);
            RECT rcInter = {};
            if (IntersectRect(&rcInter, &rcWin, &rcChild)) {
                ExcludeClipRect(hdc, rcInter.left - rcWin.left, rcInter.top - rcWin.top,
                                rcInter.right - rcWin.left, rcInter.bottom - rcWin.top);
            }
        }
    }
    FillRect(hdc, &rc, WhiteBrush());
    int count = (int)SendMessageW(hWnd, TCM_GETITEMCOUNT, 0, 0);
    int sel = (int)SendMessageW(hWnd, TCM_GETCURSEL, 0, 0);
    int rowBottom = rc.top;
    for (int i = 0; i < count; ++i) {
        RECT rcItem = {};
        if (!SendMessageW(hWnd, TCM_GETITEMRECT, i, (LPARAM)&rcItem)) continue;
        if (rcItem.bottom > rowBottom) rowBottom = rcItem.bottom;
        wchar_t buf[128] = {};
        TCITEMW tci = {};
        tci.mask = TCIF_TEXT;
        tci.pszText = buf;
        tci.cchTextMax = 128;
        SendMessageW(hWnd, TCM_GETITEMW, i, (LPARAM)&tci);

        bool selected = (i == sel);
        HFONT hFont = FontVariant(hWnd, selected ? FW_BOLD : FW_NORMAL);
        HGDIOBJ oldFont = hFont ? SelectObject(hdc, hFont) : nullptr;
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, selected ? kText : kSub);
        DrawTextW(hdc, buf, -1, &rcItem,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (oldFont) SelectObject(hdc, oldFont);
        if (hFont) DeleteObject(hFont);

        if (i + 1 < count) {
            HFONT hSep = FontVariant(hWnd, FW_NORMAL);
            HGDIOBJ oldSep = hSep ? SelectObject(hdc, hSep) : nullptr;
            SetTextColor(hdc, kBorder);
            RECT rcSep = { rcItem.right - Scale(hWnd, 4), rcItem.top,
                           rcItem.right + Scale(hWnd, 4), rcItem.bottom };
            DrawTextW(hdc, L"|", -1, &rcSep, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            if (oldSep) SelectObject(hdc, oldSep);
            if (hSep) DeleteObject(hSep);
        }
    }
    // 탭 행 아래 구분선 + 페이지 카드 테두리
    HPEN hPen = CreatePen(PS_SOLID, 1, kCardBorder);
    HGDIOBJ oldPen = SelectObject(hdc, hPen);
    HGDIOBJ oldBr = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rc.left, rowBottom, rc.right, rc.bottom);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(hPen);
}

// 더블 버퍼링으로 그린다 (깜빡임 방지)
template <typename F>
inline void PaintBuffered(HWND hWnd, HDC hdc, const RECT& rc, F&& draw) {
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;
    HDC hdcMem = CreateCompatibleDC(hdc);
    HBITMAP hbm = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBm = SelectObject(hdcMem, hbm);
    SetViewportOrgEx(hdcMem, -rc.left, -rc.top, nullptr);
    draw(hdcMem);
    SetViewportOrgEx(hdcMem, 0, 0, nullptr);
    BitBlt(hdc, rc.left, rc.top, w, h, hdcMem, 0, 0, SRCCOPY);
    SelectObject(hdcMem, oldBm);
    DeleteObject(hbm);
    DeleteDC(hdcMem);
    (void)hWnd;
}

inline void DrawControl(HWND hWnd, HDC hdc, const State* st) {
    RECT rc = {};
    GetClientRect(hWnd, &rc);
    PaintBuffered(hWnd, hdc, rc, [&](HDC hdcMem) {
        switch (st->kind) {
        case Kind::Push: DrawPush(hWnd, hdcMem, rc, st); break;
        case Kind::Check: DrawCheckRadio(hWnd, hdcMem, rc, st, false); break;
        case Kind::Radio: DrawCheckRadio(hWnd, hdcMem, rc, st, true); break;
        case Kind::Group: DrawGroup(hWnd, hdcMem, rc); break;
        case Kind::Combo: DrawCombo(hWnd, hdcMem, rc, st); break;
        case Kind::Header: DrawHeader(hWnd, hdcMem, rc); break;
        case Kind::Tab: DrawTab(hWnd, hdcMem, rc); break;
        default: break;
        }
    });
}

// 입력칸 글자 세로 가운데 정렬 (ES_MULTILINE + EM_SETRECT)
inline void CenterEditText(HWND hWnd) {
    RECT rc = {};
    GetClientRect(hWnd, &rc);
    int h = rc.bottom - rc.top;
    if (h <= 0) return;
    HDC hdc = GetDC(hWnd);
    HFONT hFont = (HFONT)SendMessageW(hWnd, WM_GETFONT, 0, 0);
    HGDIOBJ oldFont = hFont ? SelectObject(hdc, hFont) : nullptr;
    TEXTMETRICW tm = {};
    GetTextMetricsW(hdc, &tm);
    if (oldFont) SelectObject(hdc, oldFont);
    ReleaseDC(hWnd, hdc);
    int textH = tm.tmHeight;
    int top = (h - textH) / 2;
    if (top < 1) top = 1;
    RECT rcFmt = { Scale(hWnd, 6), top, rc.right - Scale(hWnd, 4), top + textH + Scale(hWnd, 2) };
    SendMessageW(hWnd, EM_SETRECT, 0, (LPARAM)&rcFmt);
}

inline LRESULT CALLBACK SubclassProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                     UINT_PTR uIdSubclass, DWORD_PTR dwRefData) {
    State* st = reinterpret_cast<State*>(dwRefData);
    switch (uMsg) {
    case WM_NCDESTROY: {
        RemoveWindowSubclass(hWnd, SubclassProc, uIdSubclass);
        RemovePropW(hWnd, L"EasyPicTheme");
        delete st;
        return DefSubclassProc(hWnd, uMsg, wParam, lParam);
    }
    case WM_ERASEBKGND:
        if (st->kind == Kind::Dialog) {
            RECT rc = {};
            GetClientRect(hWnd, &rc);
            FillRect((HDC)wParam, &rc, WhiteBrush());
            return 1;
        }
        if (st->kind != Kind::Edit && st->kind != Kind::ListView) return 1;
        break;
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORSCROLLBAR:
        if (st->kind == Kind::Dialog) {
            if (HBRUSH hbr = HandleCtlColor(uMsg, wParam, lParam)) return (LRESULT)hbr;
        }
        break;
    case WM_PAINT: {
        if (st->kind == Kind::Edit || st->kind == Kind::ListView) {
            LRESULT r = DefSubclassProc(hWnd, uMsg, wParam, lParam);
            HDC hdc = GetDC(hWnd);
            RECT rc = {};
            GetClientRect(hWnd, &rc);
            DrawBorderOverlay(hWnd, hdc, rc);
            ReleaseDC(hWnd, hdc);
            return r;
        }
        if (st->kind == Kind::Dialog) break;
        PAINTSTRUCT ps = {};
        HDC hdc = BeginPaint(hWnd, &ps);
        DrawControl(hWnd, hdc, st);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_PRINTCLIENT: {
        if (st->kind == Kind::Edit || st->kind == Kind::ListView) {
            LRESULT r = DefSubclassProc(hWnd, uMsg, wParam, lParam);
            RECT rc = {};
            GetClientRect(hWnd, &rc);
            DrawBorderOverlay(hWnd, (HDC)wParam, rc);
            return r;
        }
        if (st->kind == Kind::Dialog) break;
        DrawControl(hWnd, (HDC)wParam, st);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (!st->tracking) {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hWnd, 0 };
            TrackMouseEvent(&tme);
            st->tracking = true;
        }
        if (!st->hover) {
            st->hover = true;
            if (st->kind == Kind::Push || st->kind == Kind::Check ||
                st->kind == Kind::Radio || st->kind == Kind::Combo) {
                InvalidateRect(hWnd, nullptr, FALSE);
            }
        }
        break;
    }
    case WM_MOUSELEAVE:
        st->tracking = false;
        if (st->hover) {
            st->hover = false;
            InvalidateRect(hWnd, nullptr, FALSE);
        }
        break;
    case WM_ENABLE:
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(hWnd, nullptr, FALSE);
        break;
    case BM_SETCHECK:
    case BM_SETSTATE:
        if (st->kind == Kind::Check || st->kind == Kind::Radio || st->kind == Kind::Push) {
            LRESULT r = DefSubclassProc(hWnd, uMsg, wParam, lParam);
            InvalidateRect(hWnd, nullptr, FALSE);
            return r;
        }
        break;
    case CB_SETCURSEL:
        if (st->kind == Kind::Combo) {
            LRESULT r = DefSubclassProc(hWnd, uMsg, wParam, lParam);
            InvalidateRect(hWnd, nullptr, FALSE);
            return r;
        }
        break;
    case WM_SIZE:
        if (st->kind == Kind::Edit) {
            LRESULT r = DefSubclassProc(hWnd, uMsg, wParam, lParam);
            CenterEditText(hWnd);
            return r;
        }
        break;
    case WM_SETFONT:
        if (st->kind == Kind::Edit) {
            LRESULT r = DefSubclassProc(hWnd, uMsg, wParam, lParam);
            CenterEditText(hWnd);
            return r;
        }
        break;
    case WM_KEYDOWN:
        // 멀티라인 스타일이어도 한 줄 입력처럼 Enter는 무시
        if (st->kind == Kind::Edit && wParam == VK_RETURN) return 0;
        break;
    case WM_CHAR:
        if (st->kind == Kind::Edit && (wParam == L'\r' || wParam == L'\n')) return 0;
        break;
    case WM_PASTE:
        if (st->kind == Kind::Edit && OpenClipboard(hWnd)) {
            HANDLE hData = GetClipboardData(CF_UNICODETEXT);
            if (hData) {
                const wchar_t* p = (const wchar_t*)GlobalLock(hData);
                if (p) {
                    std::wstring s;
                    for (const wchar_t* q = p; *q; ++q) {
                        if (*q != L'\r' && *q != L'\n') s += *q;
                    }
                    GlobalUnlock(hData);
                    CloseClipboard();
                    SendMessageW(hWnd, EM_REPLACESEL, TRUE, (LPARAM)s.c_str());
                    return 0;
                }
            }
            CloseClipboard();
        }
        break;
    }
    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

inline void Subclass(HWND hWnd, Kind kind) {
    if (!hWnd || GetPropW(hWnd, L"EasyPicTheme")) return;
    State* st = new State{ kind, false, false };
    SetPropW(hWnd, L"EasyPicTheme", (HANDLE)1);
    SetWindowSubclass(hWnd, SubclassProc, 1, (DWORD_PTR)st);
}

inline void StripBorder(HWND hWnd) {
    LONG style = GetWindowLongW(hWnd, GWL_STYLE);
    LONG exStyle = GetWindowLongW(hWnd, GWL_EXSTYLE);
    SetWindowLongW(hWnd, GWL_STYLE, style & ~WS_BORDER);
    SetWindowLongW(hWnd, GWL_EXSTYLE, exStyle & ~WS_EX_CLIENTEDGE);
    SetWindowPos(hWnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
}

inline void StyleControl(HWND hWnd) {
    wchar_t cls[64] = {};
    GetClassNameW(hWnd, cls, 64);
    LONG style = GetWindowLongW(hWnd, GWL_STYLE);

    if (_wcsicmp(cls, L"Button") == 0) {
        LONG type = style & BS_TYPEMASK;
        if (type == BS_GROUPBOX) Subclass(hWnd, Kind::Group);
        else if (type == BS_AUTOCHECKBOX || type == BS_CHECKBOX ||
                 type == BS_AUTO3STATE || type == BS_3STATE) Subclass(hWnd, Kind::Check);
        else if (type == BS_AUTORADIOBUTTON || type == BS_RADIOBUTTON) Subclass(hWnd, Kind::Radio);
        else if (type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON) Subclass(hWnd, Kind::Push);
    } else if (_wcsicmp(cls, L"Edit") == 0) {
        StripBorder(hWnd);
        Subclass(hWnd, Kind::Edit);
        CenterEditText(hWnd);
    } else if (_wcsicmp(cls, L"ComboBox") == 0) {
        Subclass(hWnd, Kind::Combo);
    } else if (_wcsicmp(cls, WC_LISTVIEWW) == 0) {
        StripBorder(hWnd);
        ListView_SetBkColor(hWnd, kWhite);
        ListView_SetTextBkColor(hWnd, kWhite);
        ListView_SetTextColor(hWnd, kText);
        Subclass(hWnd, Kind::ListView);
        HWND hHeader = ListView_GetHeader(hWnd);
        if (hHeader) Subclass(hHeader, Kind::Header);
    } else if (_wcsicmp(cls, WC_TABCONTROLW) == 0) {
        // 볼드 선택 탭 글자가 잘리지 않게 패딩 확보
        SendMessageW(hWnd, TCM_SETPADDING, 0,
                     MAKELPARAM(Scale(hWnd, 10), Scale(hWnd, 4)));
        Subclass(hWnd, Kind::Tab);
    } else if (_wcsicmp(cls, PROGRESS_CLASSW) == 0) {
        SetWindowTheme(hWnd, L"", L"");
        SendMessageW(hWnd, PBM_SETBKCOLOR, 0, (LPARAM)kLightGray);
        SendMessageW(hWnd, PBM_SETBARCOLOR, 0, (LPARAM)kBlue);
    } else if (_wcsicmp(cls, L"#32770") == 0) {
        Subclass(hWnd, Kind::Dialog);
    }
    InvalidateRect(hWnd, nullptr, FALSE);
}

// 루트 아래 모든 자식 컨트롤에 테마 적용 (탭 페이지 포함)
inline void StyleTree(HWND hRoot) {
    EnumChildWindows(hRoot, [](HWND hChild, LPARAM) -> BOOL {
        StyleControl(hChild);
        return TRUE;
    }, 0);
}

// 다이얼로그 루트 자체 (흰 배경 + 캡션)
inline void StyleDialog(HWND hDlg) {
    StyleCaption(hDlg);
    Subclass(hDlg, Kind::Dialog);
}

} // namespace EasyPicTheme
