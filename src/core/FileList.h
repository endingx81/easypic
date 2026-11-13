#pragma once

#include "Common.h"

class FileList {
public:
    FileList();
    ~FileList();

    // 특정 파일을 기준으로 해당 디렉터리의 이미지 파일들을 검색 및 정렬
    bool ScanDirectory(const std::wstring& targetFilePath);

    // 네비게이션
    bool HasFiles() const { return !m_files.empty(); }
    size_t GetCount() const { return m_files.size(); }
    int GetCurrentIndex() const { return m_currentIndex; }

    std::wstring GetCurrentPath() const;
    std::wstring GetNextPath();
    std::wstring GetPrevPath();
    std::wstring GetFirstPath();
    std::wstring GetLastPath();
    std::wstring GetPathAt(int index);

    bool SetCurrentIndex(int index);
    bool SetCurrentPath(const std::wstring& path);

    // 전체 디렉터리 내 파일 전체 경로 목록 반환
    std::vector<std::wstring> GetAllPaths() const {
        std::vector<std::wstring> fullPaths;
        fullPaths.reserve(m_files.size());
        for (const auto& f : m_files) {
            fullPaths.push_back(m_directory + L"\\" + f);
        }
        return fullPaths;
    }

    // 프리페치용 앞뒤 파일 경로 목록 반환
    std::vector<std::wstring> GetAdjacentPaths(int count = 2) const;

    // 현재 파일 휴지통 삭제
    bool DeleteCurrentFile(HWND hWndParent, std::wstring& nextPathToLoad);

    // 지원 확장자인지 판별
    static bool IsSupportedImageExtension(const std::wstring& path);

    // 동영상 및 미디어 파일인지 판별 (멈춤 방지용 블랙리스트)
    static bool IsMediaOrVideoExtension(const std::wstring& path);

private:
    std::wstring m_directory;
    std::vector<std::wstring> m_files;
    int m_currentIndex = -1;
};

