#include "MenuHelper.h"
#include "../../res/resource.h"

HMENU MenuHelper::CreateImageContextMenu(int dpi, bool comicTwoPage, bool comicRTL, bool comicCover, bool comicSplitWide) {
    HMENU hMenu = CreatePopupMenu();

    // 1. 만화책 / 2페이지 양면 보기 서브메뉴 (최상단)
    HMENU hComicSub = CreatePopupMenu();
    AppendMenuW(hComicSub, MF_STRING, IDM_COMIC_OPEN_FILE, L"만화 파일 열기 (ZIP/CBZ/이미지) (&O)...\tCtrl+O");
    AppendMenuW(hComicSub, MF_STRING, IDM_COMIC_OPEN_FOLDER, L"만화 폴더 열기 (&F)...");
    AppendMenuW(hComicSub, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hComicSub, MF_STRING | (comicTwoPage ? MF_CHECKED : MF_UNCHECKED), IDM_COMIC_TWO_PAGE, L"2페이지 양면 보기 토글 (&D)\tD");
    AppendMenuW(hComicSub, MF_STRING | (comicSplitWide ? MF_CHECKED : MF_UNCHECKED), IDM_COMIC_SPLIT_WIDE, L"2페이지 합본(가로) 이미지 가운데 분할 (&S)");
    AppendMenuW(hComicSub, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hComicSub, MF_STRING | (comicRTL ? MF_CHECKED : MF_UNCHECKED), IDM_COMIC_RTL, L"우 ➡️ 좌 읽기 (만화책 표준) (&R)");
    AppendMenuW(hComicSub, MF_STRING | (!comicRTL ? MF_CHECKED : MF_UNCHECKED), IDM_COMIC_LTR, L"좌 ➡️ 우 읽기 (일반 서적) (&L)");
    AppendMenuW(hComicSub, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hComicSub, MF_STRING | (comicCover ? MF_CHECKED : MF_UNCHECKED), IDM_COMIC_COVER, L"첫 장(표지) 1장 단독 보기 (&C)");

    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hComicSub, L"만화책 / 2페이지 보기 (&M)");

    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    // 2. 크기 및 보기 모드 서브메뉴
    HMENU hViewSub = CreatePopupMenu();
    AppendMenuW(hViewSub, MF_STRING, IDM_VIEW_FIT, L"화면에 맞추기 (비율 유지) (&F)\t1");
    AppendMenuW(hViewSub, MF_STRING, IDM_VIEW_100, L"원본 크기 (100%) (&O)\t2");
    AppendMenuW(hViewSub, MF_STRING, IDM_VIEW_FIT_WIDTH, L"너비에 맞추기 (&W)\t3");
    AppendMenuW(hViewSub, MF_STRING, IDM_VIEW_FIT_HEIGHT, L"높이에 맞추기 (&H)\t4");
    AppendMenuW(hViewSub, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hViewSub, MF_STRING, IDM_VIEW_FULLSCREEN, L"전체 화면 (&S)\tF11");

    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hViewSub, L"크기 및 보기 모드 (&V)");

    // 3. 이미지 수정 및 일괄 편집 (크기 변경, 회전, 포맷 변환 등)
    AppendMenuW(hMenu, MF_STRING, IDM_IMAGE_EDIT, L"이미지 수정 및 일괄 변환 (&E)...\tCtrl+E");

    // 4. 회전 및 반전 서브메뉴
    HMENU hRotateSub = CreatePopupMenu();
    AppendMenuW(hRotateSub, MF_STRING, IDM_ROTATE_CW, L"시계방향 90° 회전 (&R)\tCtrl+R");
    AppendMenuW(hRotateSub, MF_STRING, IDM_ROTATE_CCW, L"반시계방향 90° 회전 (&L)\tCtrl+L");
    AppendMenuW(hRotateSub, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hRotateSub, MF_STRING, IDM_FLIP_H, L"좌우 반전 (&H)\tCtrl+H");
    AppendMenuW(hRotateSub, MF_STRING, IDM_FLIP_V, L"상하 반전 (&V)\tCtrl+V");

    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hRotateSub, L"회전 및 반전 (&R)");

    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    // 5. EXIF 태그 확인 및 수정 / 경로 복사
    AppendMenuW(hMenu, MF_STRING, IDM_EXIF_VIEW, L"EXIF 태그 메타데이터 확인 / 수정 (&E)\tT / I");
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_COPY_PATH, L"이미지 경로 복사 (파일명 포함) (&P)\tCtrl+Shift+C");

    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    // 6. 설정 및 종료
    AppendMenuW(hMenu, MF_STRING, IDM_CHECK_UPDATE, L"업데이트 확인 (&U)...");
    AppendMenuW(hMenu, MF_STRING, IDM_SETTINGS, L"환경설정 (확장자 연결 / 동작) (&S)...");
    AppendMenuW(hMenu, MF_STRING, IDM_EXIT, L"종료 (&X)\tEsc");

    return hMenu;
}

void MenuHelper::DestroyMenuBitmaps(HMENU hMenu) {
    // 비트맵을 사용하지 않으므로 no-op
}
