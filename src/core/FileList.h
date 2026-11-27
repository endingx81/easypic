#pragma once

#include "Common.h"

struct FileItem {
    bool isFromArchive = false;
    std::wstring filePath;          // 디스크 파일 경로 또는 ZIP 파일 경로
    int archiveEntryIndex = -1;     // ZIP 내부 엔트리 인덱스 (-1이면 일반 파일)
    std::wstring displayName;       // 표시용 파일명 (또는 ZIP 내부 상대 경로)
    ULONGLONG fileSize = 0;
};

class FileList {
public:
    FileList();
    ~FileList();

    // 대상 경로 자동 판별 (폴더, ZIP/CBZ 압축파일, 일반 이미지 파일)
    bool Scan(const std::wstring& targetPath);

    // 특정 파일을 기준으로 해당 디렉터리의 이미지 파일들을 검색 및 정렬
    bool ScanDirectory(const std::wstring& targetFilePath);

    // ZIP / CBZ 압축 파일 내부 이미지 엔트리 검색 및 정렬
    bool ScanArchive(const std::wstring& archiveFilePath);

    // 네비게이션
    bool HasFiles() const { return !m_items.empty(); }
    size_t GetCount() const { return m_items.size(); }
    int GetCurrentIndex() const { return m_currentIndex; }

    const FileItem* GetCurrentItem() const;
    const FileItem* GetItemAt(int index) const;

    std::wstring GetCurrentPath() const;
    std::wstring GetNextPath();
    std::wstring GetPrevPath();
    std::wstring GetFirstPath();
    std::wstring GetLastPath();
    std::wstring GetPathAt(int index);

    bool SetCurrentIndex(int index);
    bool SetCurrentPath(const std::wstring& path);

    // 압축 파일 모드 여부
    bool IsArchiveMode() const { return m_isArchiveMode; }
    std::wstring GetArchivePath() const { return m_archivePath; }

    // 전체 디렉터리 내 파일 전체 경로 목록 반환
    std::vector<std::wstring> GetAllPaths() const;

    // 프리페치용 앞뒤 아이템 목록 반환
    std::vector<FileItem> GetAdjacentItems(int count = 2) const;

    // 현재 파일 휴지통 삭제
    bool DeleteCurrentFile(HWND hWndParent, std::wstring& nextPathToLoad);

    // 지원 확장자인지 판별
    static bool IsSupportedImageExtension(const std::wstring& path);

    // 압축 파일 확장자인지 판별 (.zip, .cbz)
    static bool IsArchiveExtension(const std::wstring& path);

    // 동영상 및 미디어 파일인지 판별 (멈춤 방지용 블랙리스트)
    static bool IsMediaOrVideoExtension(const std::wstring& path);

private:
    std::wstring m_directory;
    bool m_isArchiveMode = false;
    std::wstring m_archivePath;

    std::vector<FileItem> m_items;
    int m_currentIndex = -1;
};
