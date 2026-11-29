#pragma once

#include "Common.h"

struct ExtensionItem {
    std::wstring ext;         // 예: L".jpg"
    std::wstring description; // 예: L"JPEG 이미지"
    bool registered = false;
};

class FileAssociation {
public:
    static std::wstring GetExecutablePath();
    static std::wstring GetExecutableDir();

    // 지원 확장자 목록 반환
    static std::vector<ExtensionItem> GetSupportedExtensions();

    // 특정 확장자 등록 상태 확인
    static bool IsExtensionRegistered(const std::wstring& ext);

    // 확장자 연결 등록 / 해제
    static bool RegisterExtension(const std::wstring& ext);
    static bool UnregisterExtension(const std::wstring& ext);

    // 전체 확장자 일괄 등록 / 해제
    static bool RegisterAll();
    static bool UnregisterAll();

    // 탐색기 우클릭 "EasyPic으로 보기" 셸 메뉴 등록 / 해제
    static bool RegisterShellContextMenu(bool notify = true);
    static bool UnregisterShellContextMenu(bool notify = true);

    // Windows 11 기본 앱 설정 페이지 열기
    static void OpenWindowsDefaultAppsSettings();

    // 앱 기능 및 ProgID 등록
    static bool RegisterCapabilities();

    // 열려 있는 탐색기 프로세스를 부드럽게 재시동하여 셸 확장 즉각 반영
    static void RestartExplorer();
};
