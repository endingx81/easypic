#include "FileList.h"
#include "miniz.h"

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

bool FileList::IsArchiveExtension(const std::wstring& path) {
    LPCWSTR ext = PathFindExtensionW(path.c_str());
    if (!ext || *ext == L'\0') return false;

    return (_wcsicmp(ext, L".zip") == 0 || _wcsicmp(ext, L".cbz") == 0);
}

bool FileList::IsSupportedImageExtension(const std::wstring& path) {
    if (IsMediaOrVideoExtension(path)) return false;

    LPCWSTR ext = PathFindExtensionW(path.c_str());
    if (!ext || *ext == L'\0') return false;

    // 대폭 확장된 모든 지원 이미지 포맷 38종 + 추가 호환 포맷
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

bool FileList::Scan(const std::wstring& targetPath) {
    DWORD attr = GetFileAttributesW(targetPath.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
        // 디렉터리인 경우 내부의 첫 번째 이미지를 찾아 ScanDirectory 실행
        std::wstring searchPattern = targetPath + L"\\*.*";
        WIN32_FIND_DATAW ffd;
        HANDLE hFind = FindFirstFileW(searchPattern.c_str(), &ffd);
        if (hFind != INVALID_HANDLE_VALUE) {
            do {
                if (!(ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    if (IsSupportedImageExtension(ffd.cFileName)) {
                        std::wstring firstFile = targetPath + L"\\" + ffd.cFileName;
                        FindClose(hFind);
                        return ScanDirectory(firstFile);
                    } else if (IsArchiveExtension(ffd.cFileName)) {
                        std::wstring archiveFile = targetPath + L"\\" + ffd.cFileName;
                        FindClose(hFind);
                        return ScanArchive(archiveFile);
                    }
                }
            } while (FindNextFileW(hFind, &ffd));
            FindClose(hFind);
        }
        return false;
    }

    if (IsArchiveExtension(targetPath)) {
        return ScanArchive(targetPath);
    }

    return ScanDirectory(targetPath);
}

bool FileList::ScanArchive(const std::wstring& archiveFilePath) {
    m_items.clear();
    m_currentIndex = -1;
    m_isArchiveMode = false;
    m_archivePath.clear();

    // UTF-16 경로를 UTF-8로 변환 (miniz 전달용)
    int len = WideCharToMultiByte(CP_UTF8, 0, archiveFilePath.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (len <= 0) return false;
    std::string utf8Path(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, archiveFilePath.c_str(), -1, &utf8Path[0], len, nullptr, nullptr);

    mz_zip_archive zip = { 0 };
    if (!mz_zip_reader_init_file(&zip, utf8Path.c_str(), 0)) {
        return false;
    }

    mz_uint numFiles = mz_zip_reader_get_num_files(&zip);
    for (mz_uint i = 0; i < numFiles; ++i) {
        if (mz_zip_reader_is_file_a_directory(&zip, i)) {
            continue;
        }

        mz_zip_archive_file_stat file_stat;
        if (!mz_zip_reader_file_stat(&zip, i, &file_stat)) {
            continue;
        }

        // 엔트리 이름 디코딩 (UTF-8 우선, 실패 시 ANSI/CP949)
        int wlen = MultiByteToWideChar(CP_UTF8, 0, file_stat.m_filename, -1, nullptr, 0);
        std::wstring innerName;
        if (wlen > 1) {
            innerName.resize(wlen - 1);
            MultiByteToWideChar(CP_UTF8, 0, file_stat.m_filename, -1, &innerName[0], wlen);
        } else {
            wlen = MultiByteToWideChar(CP_ACP, 0, file_stat.m_filename, -1, nullptr, 0);
            if (wlen > 1) {
                innerName.resize(wlen - 1);
                MultiByteToWideChar(CP_ACP, 0, file_stat.m_filename, -1, &innerName[0], wlen);
            }
        }

        if (IsSupportedImageExtension(innerName)) {
            FileItem item;
            item.isFromArchive = true;
            item.filePath = archiveFilePath;
            item.archiveEntryIndex = (int)i;
            item.displayName = innerName;
            item.fileSize = file_stat.m_uncomp_size;
            m_items.push_back(item);
        }
    }

    mz_zip_reader_end(&zip);

    if (m_items.empty()) {
        return false;
    }

    // 자연어 정렬 (001.jpg, 002.jpg, 010.jpg)
    std::sort(m_items.begin(), m_items.end(), [](const FileItem& a, const FileItem& b) {
        return StrCmpLogicalW(a.displayName.c_str(), b.displayName.c_str()) < 0;
    });

    m_isArchiveMode = true;
    m_archivePath = archiveFilePath;
    m_currentIndex = 0;

    wchar_t dirBuffer[MAX_PATH];
    wcscpy_s(dirBuffer, archiveFilePath.c_str());
    PathRemoveFileSpecW(dirBuffer);
    m_directory = dirBuffer;

    return true;
}

bool FileList::ScanDirectory(const std::wstring& targetFilePath) {
    m_items.clear();
    m_currentIndex = -1;
    m_isArchiveMode = false;
    m_archivePath.clear();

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
                FileItem item;
                item.isFromArchive = false;
                item.filePath = m_directory + L"\\" + ffd.cFileName;
                item.archiveEntryIndex = -1;
                item.displayName = ffd.cFileName;
                ULARGE_INTEGER ulSize;
                ulSize.LowPart = ffd.nFileSizeLow;
                ulSize.HighPart = ffd.nFileSizeHigh;
                item.fileSize = ulSize.QuadPart;
                m_items.push_back(item);
            }
        }
    } while (FindNextFileW(hFind, &ffd));

    FindClose(hFind);

    if (m_items.empty()) {
        return false;
    }

    // 탐색기 호환 자연어 정렬 (Natural Sort: 1.jpg, 2.jpg, 10.jpg)
    std::sort(m_items.begin(), m_items.end(), [](const FileItem& a, const FileItem& b) {
        return StrCmpLogicalW(a.filePath.c_str(), b.filePath.c_str()) < 0;
    });

    // 현재 열린 파일의 인덱스 탐색
    SetCurrentPath(targetFilePath);

    return true;
}

const FileItem* FileList::GetCurrentItem() const {
    if (m_currentIndex >= 0 && m_currentIndex < (int)m_items.size()) {
        return &m_items[m_currentIndex];
    }
    return nullptr;
}

const FileItem* FileList::GetItemAt(int index) const {
    if (index >= 0 && index < (int)m_items.size()) {
        return &m_items[index];
    }
    return nullptr;
}

std::wstring FileList::GetCurrentPath() const {
    if (m_currentIndex >= 0 && m_currentIndex < (int)m_items.size()) {
        if (m_items[m_currentIndex].isFromArchive) {
            return m_items[m_currentIndex].filePath + L"|" + m_items[m_currentIndex].displayName;
        }
        return m_items[m_currentIndex].filePath;
    }
    return L"";
}

std::wstring FileList::GetNextPath() {
    if (m_items.empty()) return L"";
    m_currentIndex = (m_currentIndex + 1) % (int)m_items.size();
    return GetCurrentPath();
}

std::wstring FileList::GetPrevPath() {
    if (m_items.empty()) return L"";
    m_currentIndex = (m_currentIndex - 1 + (int)m_items.size()) % (int)m_items.size();
    return GetCurrentPath();
}

std::wstring FileList::GetFirstPath() {
    if (m_items.empty()) return L"";
    m_currentIndex = 0;
    return GetCurrentPath();
}

std::wstring FileList::GetLastPath() {
    if (m_items.empty()) return L"";
    m_currentIndex = (int)m_items.size() - 1;
    return GetCurrentPath();
}

std::wstring FileList::GetPathAt(int index) {
    if (index >= 0 && index < (int)m_items.size()) {
        m_currentIndex = index;
        return GetCurrentPath();
    }
    return L"";
}

bool FileList::SetCurrentIndex(int index) {
    if (index >= 0 && index < (int)m_items.size()) {
        m_currentIndex = index;
        return true;
    }
    return false;
}

bool FileList::SetCurrentPath(const std::wstring& path) {
    if (IsMediaOrVideoExtension(path)) {
        if (!m_items.empty()) {
            m_currentIndex = 0;
            return true;
        }
        return false;
    }

    for (size_t i = 0; i < m_items.size(); ++i) {
        if (_wcsicmp(m_items[i].filePath.c_str(), path.c_str()) == 0) {
            m_currentIndex = (int)i;
            return true;
        }
    }

    if (!path.empty() && IsSupportedImageExtension(path) && !m_isArchiveMode) {
        FileItem item;
        item.isFromArchive = false;
        item.filePath = path;
        item.archiveEntryIndex = -1;
        item.displayName = PathFindFileNameW(path.c_str());
        m_items.push_back(item);
        m_currentIndex = (int)m_items.size() - 1;
        return true;
    }

    if (!m_items.empty()) {
        m_currentIndex = 0;
        return true;
    }

    return false;
}

std::vector<std::wstring> FileList::GetAllPaths() const {
    std::vector<std::wstring> paths;
    paths.reserve(m_items.size());
    for (const auto& it : m_items) {
        paths.push_back(it.filePath);
    }
    return paths;
}

std::vector<FileItem> FileList::GetAdjacentItems(int count) const {
    std::vector<FileItem> result;
    if (m_items.size() <= 1 || m_currentIndex < 0) return result;

    int total = (int)m_items.size();
    // 다음 항목들
    for (int i = 1; i <= count; ++i) {
        int nextIdx = (m_currentIndex + i) % total;
        result.push_back(m_items[nextIdx]);
    }
    // 이전 항목들
    for (int i = 1; i <= count; ++i) {
        int prevIdx = (m_currentIndex - i + total) % total;
        result.push_back(m_items[prevIdx]);
    }

    return result;
}

bool FileList::DeleteCurrentFile(HWND hWndParent, std::wstring& nextPathToLoad) {
    if (m_currentIndex < 0 || m_currentIndex >= (int)m_items.size()) {
        return false;
    }

    if (m_items[m_currentIndex].isFromArchive) {
        MessageBoxW(hWndParent, L"압축 파일(ZIP/CBZ) 내부 이미지는 직접 삭제할 수 없습니다.", L"삭제 불가 - EasyPic", MB_OK | MB_ICONINFORMATION);
        return false;
    }

    std::wstring target = m_items[m_currentIndex].filePath;

    // 확인 질문
    std::wstring msg = L"이 이미지를 휴지통으로 이동하시겠습니까?\n\n" + target;
    if (MessageBoxW(hWndParent, msg.c_str(), L"파일 삭제 확인 - EasyPic", MB_YESNO | MB_ICONQUESTION) != IDYES) {
        return false;
    }

    // Windows 휴지통 이동 (SHFileOperationW FOF_ALLOWUNDO)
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
    m_items.erase(m_items.begin() + m_currentIndex);

    if (m_items.empty()) {
        m_currentIndex = -1;
        nextPathToLoad = L"";
    } else {
        if (m_currentIndex >= (int)m_items.size()) {
            m_currentIndex = (int)m_items.size() - 1;
        }
        nextPathToLoad = GetCurrentPath();
    }

    return true;
}
