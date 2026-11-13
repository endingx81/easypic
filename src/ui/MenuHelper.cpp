#include "MenuHelper.h"

HMENU MenuHelper::CreateImageContextMenu(int dpi) {
    HMENU hMenu = CreatePopupMenu();

    // 1. 네비게이션
    AppendMenuW(hMenu, MF_STRING, IDM_PREV_IMAGE, L"이전 이미지 (&P)\tLeft / PageUp");
    AppendMenuW(hMenu, MF_STRING, IDM_NEXT_IMAGE, L"다음 이미지 (&N)\tRight / PageDown");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    // 2. 크기 및 보기 모드 서브메뉴
    HMENU hViewSub = CreatePopupMenu();
    AppendMenuW(hViewSub, MF_STRING, IDM_VIEW_FIT, L"화면 스마트 맞춤 (작은 이미지는 100%) (&F)\t1");
    AppendMenuW(hViewSub, MF_STRING, IDM_VIEW_FIT_ALWAYS, L"화면 크기에 꽉 채우기 (확대/축소 모두) (&S)\t5");
    AppendMenuW(hViewSub, MF_STRING, IDM_VIEW_100, L"원본 크기 (100%) (&A)\t2");
    AppendMenuW(hViewSub, MF_STRING, IDM_VIEW_FIT_WIDTH, L"창 너비 맞춤 (&W)\t3");
    AppendMenuW(hViewSub, MF_STRING, IDM_VIEW_FIT_HEIGHT, L"창 높이 맞춤 (&H)\t4");
    AppendMenuW(hViewSub, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hViewSub, MF_STRING, IDM_VIEW_FULLSCREEN, L"전체화면 전환 (&U)\tF11");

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

    // 4. EXIF 태그 확인 및 수정
    AppendMenuW(hMenu, MF_STRING, IDM_EXIF_VIEW, L"EXIF 태그 메타데이터 확인 / 수정 (&E)\tT / I");

    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    // 5. 파일 작업
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_OPEN, L"다른 이미지 열기 (&O)...\tCtrl+O");
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_COPY, L"이미지 클립보드 복사 (&C)\tCtrl+C");
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_DELETE, L"휴지통으로 삭제 (&D)\tDelete");

    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    // 6. 설정 및 종료
    AppendMenuW(hMenu, MF_STRING, IDM_SETTINGS, L"환경설정 (확장자 연결 / 동작) (&S)...");
    AppendMenuW(hMenu, MF_STRING, IDM_EXIT, L"종료 (&X)\tEsc");

    return hMenu;
}

void MenuHelper::DestroyMenuBitmaps(HMENU hMenu) {
    // 비트맵을 사용하지 않으므로 no-op
}
