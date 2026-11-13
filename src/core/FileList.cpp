#include "FileList.h"

FileList::FileList() {
}

FileList::~FileList() {
}

bool FileList::IsMediaOrVideoExtension(const std::wstring& path) {
    LPCWSTR ext = PathFindExtensionW(path.c_str());
    if (!ext || *ext == L'\0') return false;

    // 동영상 및 오디오 미디어 파일 블랙리스트
    static const wchar_t* mediaExts[] = {
        L".mp4", L".m4v", L".mkv", L".avi", L".mov", L".wmv", L".flv", L".webm",
        L".mpg", L".mpeg", L".mpe", L".m1v", L".m2v", L".ts", L".tp", L".m2ts",
        L".mts", L".3gp", L".3g2", L".vob", L".asf", L".asx", L".rm", L".rmvb",
        L".divx", L".ogv", L".mp3", L".wav", L".wma", L".flac", L".aac", L".ogg", L".m4a"
    };

    for (const auto& s : mediaExts) {
        if (_wcsicmp(ext, s) == 0) {
            return true;
        }
    }
    return false;
}

bool FileList::IsSupportedImageExtension(const std::wstring& path) {
    if (IsMediaOrVideoExtension(path)) return false;

    LPCWSTR ext = PathFindExtensionW(path.c_str());
    if (!ext || *ext == L'\0') return false;

    // 대폭 확장된 모든 지원 이미지 포맷 36종
    static const wchar_t* supported[] = {
        // 1. 기본 웹/사진 포맷
        L".jpg", L".jpeg", L".jpe", L".jfif", L".png", L".gif",
        L".bmp", L".dib", L".rle", L".webp", L".tiff", L".tif",
        L".ico", L".cur", L".ani",
        // 2. 차세대 압축 포맷
        L".heic", L".heif", L".avif", L".jxl", L".hdp", L".wdp", L".wmp",
        // 3. 그래픽/디자인 포맷
        L".tga", L".targa", L".psd", L".hdr", L".dds", L".pcx",
        // 4. Netpbm 포맷
        L".ppm", L".pgm", L".pbm", L".pnm", L".pam",
        // 5. 카메라 RAW 포맷
        L".dng", L".cr2", L".cr3", L".nef", L".arw", L".rw2", L".pef", L".orf", L".raf", L".srw"
    };

    for (const auto& s : supported) {
        if (_wcsicmp(ext, s) == 0) {
            return true;
        }
    }
    return false;
}

bool FileList::ScanDirectory(const std::wstring& targetFilePath) {
    m_files.clear();
    m_currentIndex = -1;

    wchar_t dirBuffer[MAX_PATH];
    wcscpy_s(dirBuffer, targetFilePath.c_str());
    PathRemoveFileSpecW(dirBuffer);
    m_directory = dirBuffer;

    std::wstring searchPattern = m_directory + L"\\*.*";
    WIN32_FIND_DATAW ffd;
    HANDLE hFind = FindFirstFileW(searchPattern.c_str(), &ffd);
    if (hFind == INVALID_HANDLE_VALUE) {
        return false;
    }

    do {
        if (!(ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            // 동영상 파일은 즉각 스킵 (0ms 블로킹 방어)
            if (IsMediaOrVideoExtension(ffd.cFileName)) {
                continue;
            }
            if (IsSupportedImageExtension(ffd.cFileName)) {
                std::wstring full = m_directory + L"\\" + ffd.cFileName;
                m_files.push_back(full);
            }
        }
    } while (FindNextFileW(hFind, &ffd));

    FindClose(hFind);

    if (m_files.empty()) {
        return false;
    }

    // 탐색기 호환 자연어 정렬 (Natural Sort: 1.jpg, 2.jpg, 10.jpg)
    std::sort(m_files.begin(), m_files.end(), [](const std::wstring& a, const std::wstring& b) {
        return StrCmpLogicalW(a.c_str(), b.c_str()) < 0;
    });

    // 현재 열린 파일의 인덱스 탐색
    SetCurrentPath(targetFilePath);

    return true;
}

std::wstring FileList::GetCurrentPath() const {
    if (m_currentIndex >= 0 && m_currentIndex < (int)m_files.size()) {
        return m_files[m_currentIndex];
    }
    return L"";
}

std::wstring FileList::GetNextPath() {
    if (m_files.empty()) return L"";
    m_currentIndex = (m_currentIndex + 1) % (int)m_files.size();
    return m_files[m_currentIndex];
}

std::wstring FileList::GetPrevPath() {
    if (m_files.empty()) return L"";
    m_currentIndex = (m_currentIndex - 1 + (int)m_files.size()) % (int)m_files.size();
    return m_files[m_currentIndex];
}

std::wstring FileList::GetFirstPath() {
    if (m_files.empty()) return L"";
    m_currentIndex = 0;
    return m_files[m_currentIndex];
}

std::wstring FileList::GetLastPath() {
    if (m_files.empty()) return L"";
    m_currentIndex = (int)m_files.size() - 1;
    return m_files[m_currentIndex];
}

std::wstring FileList::GetPathAt(int index) {
    if (index >= 0 && index < (int)m_files.size()) {
        m_currentIndex = index;
        return m_files[m_currentIndex];
    }
    return L"";
}

bool FileList::SetCurrentIndex(int index) {
    if (index >= 0 && index < (int)m_files.size()) {
        m_currentIndex = index;
        return true;
    }
    return false;
}

bool FileList::SetCurrentPath(const std::wstring& path) {
    if (IsMediaOrVideoExtension(path)) {
        // 동영상 파일은 절대 추가하지 않음
        if (!m_files.empty()) {
            m_currentIndex = 0;
            return true;
        }
        return false;
    }

    for (size_t i = 0; i < m_files.size(); ++i) {
        if (_wcsicmp(m_files[i].c_str(), path.c_str()) == 0) {
            m_currentIndex = (int)i;
            return true;
        }
    }
    // 목록에 없고, 지원하는 정식 이미지 포맷인 경우에만 추가
    if (!path.empty() && IsSupportedImageExtension(path)) {
        m_files.push_back(path);
        m_currentIndex = (int)m_files.size() - 1;
        return true;
    }

    // 폴더 내 다른 이미지가 있다면 0번으로 연결
    if (!m_files.empty()) {
        m_currentIndex = 0;
        return true;
    }

    return false;
}

std::vector<std::wstring> FileList::GetAdjacentPaths(int count) const {
    std::vector<std::wstring> result;
    if (m_files.size() <= 1 || m_currentIndex < 0) return result;

    int total = (int)m_files.size();
    // 다음 파일들
    for (int i = 1; i <= count; ++i) {
        int nextIdx = (m_currentIndex + i) % total;
        result.push_back(m_files[nextIdx]);
    }
    // 이전 파일들
    for (int i = 1; i <= count; ++i) {
        int prevIdx = (m_currentIndex - i + total) % total;
        result.push_back(m_files[prevIdx]);
    }

    return result;
}

bool FileList::DeleteCurrentFile(HWND hWndParent, std::wstring& nextPathToLoad) {
    if (m_currentIndex < 0 || m_currentIndex >= (int)m_files.size()) {
        return false;
    }

    std::wstring target = m_files[m_currentIndex];

    // 확인 질문
    std::wstring msg = L"이 이미지를 휴지통으로 이동하시겠습니까?\n\n" + target;
    if (MessageBoxW(hWndParent, msg.c_str(), L"파일 삭제 확인 - EasyPic", MB_YESNO | MB_ICONQUESTION) != IDYES) {
        return false;
    }

    // Windows 휴지통 이동 (SHFileOperationW FOF_ALLOWUNDO)
    // pFrom은 double null-terminated 문자열이어야 함
    std::vector<wchar_t> doubleNull(target.length() + 2, L'\0');
    wcsncpy_s(doubleNull.data(), doubleNull.size(), target.c_str(), target.length());

    SHFILEOPSTRUCTW shfo = { 0 };
    shfo.hwnd = hWndParent;
    shfo.wFunc = FO_DELETE;
    shfo.pFrom = doubleNull.data();
    shfo.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT;

    int res = SHFileOperationW(&shfo);
    if (res != 0 || shfo.fAnyOperationsAborted) {
        MessageBoxW(hWndParent, L"파일을 휴지통으로 이동하지 못했습니다.", L"삭제 실패", MB_OK | MB_ICONERROR);
        return false;
    }

    // 목록에서 제거
    m_files.erase(m_files.begin() + m_currentIndex);

    if (m_files.empty()) {
        m_currentIndex = -1;
        nextPathToLoad = L"";
    } else {
        if (m_currentIndex >= (int)m_files.size()) {
            m_currentIndex = (int)m_files.size() - 1;
        }
        nextPathToLoad = m_files[m_currentIndex];
    }

    return true;
}

