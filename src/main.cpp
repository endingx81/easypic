#include "Common.h"
#include "ImageEngine.h"
#include "MainWindow.h"
#include "FileAssociation.h"
#include <clocale>

int WINAPI wWinMain(
    _In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ LPWSTR lpCmdLine,
    _In_ int nShowCmd
) {
    // 1. Per-Monitor V2 DPI Awareness 최우선 활성화
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    // 2. CRT 유니코드 로케일 설정
    std::setlocale(LC_ALL, "");

    // 3. COM 및 공용 컨트롤 초기화
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    INITCOMMONCONTROLSEX icce = { sizeof(INITCOMMONCONTROLSEX) };
    icce.dwICC = ICC_WIN95_CLASSES | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icce);

    // 4. 커맨드라인 인자 파싱
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    std::wstring openTarget;

    if (argv && argc > 1) {
        for (int i = 1; i < argc; ++i) {
            std::wstring arg = argv[i];
            if (_wcsicmp(arg.c_str(), L"--register") == 0) {
                FileAssociation::RegisterAll();
                LocalFree(argv);
                CoUninitialize();
                return 0;
            } else if (_wcsicmp(arg.c_str(), L"--restart-shell") == 0) {
                FileAssociation::RestartExplorer();
                LocalFree(argv);
                CoUninitialize();
                return 0;
            } else if (_wcsicmp(arg.c_str(), L"--unregister") == 0) {
                FileAssociation::UnregisterAll();
                LocalFree(argv);
                CoUninitialize();
                return 0;
            } else if (!arg.empty() && arg[0] != L'-') {
                openTarget = arg;
            }
        }
    }

    if (argv) {
        LocalFree(argv);
    }

    // 5. 초고속 WIC 엔진 초기화
    if (!ImageEngine::Instance().Initialize()) {
        MessageBoxW(nullptr, L"WIC 이미지 엔진을 초기화하지 못했습니다.", L"EasyPic 오류", MB_OK | MB_ICONERROR);
        CoUninitialize();
        return 1;
    }

    // 최초 실행 시 또는 필요 시 기본 앱 및 ProgID 등록
    FileAssociation::RegisterCapabilities();

    // 6. 메인 뷰어 윈도우 생성 (그림 파일을 열었을 때만 최대화, 단독 실행 시 일반 창 크기)
    int showCmd = openTarget.empty() ? SW_SHOWNORMAL : SW_MAXIMIZE;
    if (!MainWindow::Instance().Create(hInstance, showCmd)) {
        ImageEngine::Instance().Shutdown();
        CoUninitialize();
        return 1;
    }

    // 파일 열기 인자가 있는 경우 로드
    if (!openTarget.empty()) {
        LogDebug(L"[main] openTarget: %s", openTarget.c_str());
        MainWindow::Instance().OpenFile(openTarget);
    }

    // 7. 메시지 루프 실행
    int ret = MainWindow::Instance().Run();

    // 8. 엔진 정리
    ImageEngine::Instance().Shutdown();
    CoUninitialize();

    return ret;
}

