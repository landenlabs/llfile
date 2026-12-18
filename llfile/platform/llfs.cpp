//-----------------------------------------------------------------------------
// llfs - File system operations (Phase 6 helper).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#include "llfs.h"
#include "../llplatform.h"

// ---------------------------------------------------------------------------
bool LLFs::GetFileInfo(const char* path, LLFileInfo& info, bool allowDirs)
{
#ifdef HAVE_WIN
    const DWORD SHARE_ALL = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    HANDLE hnd = CreateFile(path, FILE_READ_ATTRIBUTES, SHARE_ALL, 0, OPEN_EXISTING,
        allowDirs ? FILE_FLAG_BACKUP_SEMANTICS : 0, 0);
    bool okay = (hnd != INVALID_HANDLE_VALUE) && GetFileInformationByHandle(hnd, &info) != 0;
    if (hnd != INVALID_HANDLE_VALUE)
        CloseHandle(hnd);
    if (!okay)
        memset(&info, 0, sizeof(info));
    return okay;
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::SetModTime(const char* path, const LLFileTime& utcTime)
{
#ifdef HAVE_WIN
    HANDLE hnd = CreateFile(path, GENERIC_READ | FILE_WRITE_ATTRIBUTES, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (hnd == INVALID_HANDLE_VALUE)
        return false;
    bool okay = SetFileTime(hnd, NULL, NULL, &utcTime) != 0;
    CloseHandle(hnd);
    return okay;
#endif
}

// ---------------------------------------------------------------------------
LLAttr LLFs::GetAttributes(const char* path)
{
#ifdef HAVE_WIN
    return GetFileAttributes(path);
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::SetAttributes(const char* path, LLAttr attr)
{
#ifdef HAVE_WIN
    return SetFileAttributes(path, attr) != 0;
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::FullPath(const char* path, char* buf, size_t bufSize)
{
#ifdef HAVE_WIN
    DWORD len = GetFullPathName(path, (DWORD)bufSize, buf, NULL);
    return len != 0 && len < bufSize;
#endif
}

// ---------------------------------------------------------------------------
std::string LLFs::FullPath(const char* path)
{
#ifdef HAVE_WIN
    DWORD len = GetFullPathName(path, 0, NULL, NULL);
    if (len == 0)
        return std::string();
    std::string full(len, '\0');
    len = GetFullPathName(path, len, &full[0], NULL);
    full.resize(len);
    return full;
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::CurrentDir(char* buf, size_t bufSize)
{
#ifdef HAVE_WIN
    DWORD len = GetCurrentDirectory((DWORD)bufSize, buf);
    return len != 0 && len < bufSize;
#endif
}

// ---------------------------------------------------------------------------
std::string LLFs::CurrentDir()
{
#ifdef HAVE_WIN
    DWORD len = GetCurrentDirectory(0, NULL);
    if (len == 0)
        return std::string();
    std::string dir(len, '\0');
    len = GetCurrentDirectory(len, &dir[0]);
    dir.resize(len);
    return dir;
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::SetCurrentDir(const char* path)
{
#ifdef HAVE_WIN
    return SetCurrentDirectory(path) != 0;
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::MakeDir(const char* path)
{
#ifdef HAVE_WIN
    return CreateDirectory(path, NULL) != 0;
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::Move(const char* src, const char* dst, uint32_t moveFlags)
{
#ifdef HAVE_WIN
    return MoveFileEx(src, dst, moveFlags) != 0;
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::Delete(const char* path)
{
#ifdef HAVE_WIN
    return DeleteFile(path) != 0;
#endif
}
