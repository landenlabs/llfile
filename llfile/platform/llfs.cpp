//-----------------------------------------------------------------------------
// llfs - File system operations (Phase 6 helper).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#include "llfs.h"
#include "../llplatform.h"

// ---------------------------------------------------------------------------
#ifdef HAVE_WIN
namespace {
struct CopyProgressData
{
    LLProgressCb cb;
    void*        data;
};

DWORD CALLBACK CopyProgressRoutine(
    LARGE_INTEGER totalFileSize, LARGE_INTEGER totalBytesTransferred,
    LARGE_INTEGER /*streamSize*/, LARGE_INTEGER /*streamBytesTransferred*/,
    DWORD /*streamNumber*/, DWORD /*callbackReason*/,
    HANDLE /*srcFile*/, HANDLE /*dstFile*/, LPVOID lpData)
{
    const CopyProgressData* pData = (const CopyProgressData*)lpData;
    switch (pData->cb(totalFileSize.QuadPart, totalBytesTransferred.QuadPart, pData->data))
    {
    case LLProgressQuiet:  return PROGRESS_QUIET;
    case LLProgressCancel: return PROGRESS_CANCEL;
    default:               return PROGRESS_CONTINUE;
    }
}
}
#endif

bool LLFs::Copy(const char* src, const char* dst, LLProgressCb progressCb, void* data,
    int* pCancel, unsigned flags)
{
#ifdef HAVE_WIN
    DWORD copyFlags = 0;
    if (flags & LLCopyFailIfExists)
        copyFlags |= COPY_FILE_FAIL_IF_EXISTS;
    if (flags & LLCopySymlink)
        copyFlags |= COPY_FILE_COPY_SYMLINK;
    CopyProgressData progress = { progressCb, data };
    return CopyFileEx(src, dst, progressCb ? CopyProgressRoutine : NULL,
        progressCb ? &progress : NULL, (LPBOOL)pCancel, copyFlags) != 0;
#endif
}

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

// ===========================================================================
bool LLFile::Open(const char* path, Mode mode, unsigned hints)
{
    Close();
#ifdef HAVE_WIN
    DWORD access, share, disposition;
    switch (mode)
    {
    case eAppend:
        access = FILE_APPEND_DATA;
        share = FILE_SHARE_READ;
        disposition = OPEN_ALWAYS;
        break;
    case eWriteExisting:
        access = GENERIC_WRITE;
        share = FILE_SHARE_READ | FILE_SHARE_WRITE;
        disposition = OPEN_EXISTING;
        break;
    default:
        access = GENERIC_READ;
        share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
        disposition = OPEN_EXISTING;
        break;
    }
    DWORD flags = FILE_ATTRIBUTE_NORMAL;
    if (hints & eSequential)
        flags |= FILE_FLAG_SEQUENTIAL_SCAN;
    if (hints & ePosixNames)
        flags |= FILE_FLAG_POSIX_SEMANTICS;
    m_hnd = CreateFile(path, access, share, NULL, disposition, flags, NULL);
    m_owned = true;
    return m_hnd != INVALID_HANDLE_VALUE;
#endif
}

// ---------------------------------------------------------------------------
void LLFile::OpenStdIn()
{
    Close();
#ifdef HAVE_WIN
    m_hnd = GetStdHandle(STD_INPUT_HANDLE);
#endif
    m_owned = false;
}

// ---------------------------------------------------------------------------
void LLFile::OpenStdOut()
{
    Close();
#ifdef HAVE_WIN
    m_hnd = GetStdHandle(STD_OUTPUT_HANDLE);
#endif
    m_owned = false;
}

// ---------------------------------------------------------------------------
bool LLFile::IsOpen() const
{
#ifdef HAVE_WIN
    return m_hnd != INVALID_HANDLE_VALUE && m_hnd != NULL;
#endif
}

// ---------------------------------------------------------------------------
void LLFile::Close()
{
#ifdef HAVE_WIN
    if (m_owned && IsOpen())
        CloseHandle(m_hnd);
    m_hnd = INVALID_HANDLE_VALUE;
#endif
    m_owned = false;
}

// ---------------------------------------------------------------------------
bool LLFile::Read(void* buf, size_t len, size_t& readLen)
{
#ifdef HAVE_WIN
    DWORD rlen = 0;
    bool okay = ReadFile(m_hnd, buf, (DWORD)len, &rlen, NULL) != 0;
    readLen = rlen;
    return okay;
#endif
}

// ---------------------------------------------------------------------------
bool LLFile::Write(const void* buf, size_t len, size_t& writtenLen)
{
#ifdef HAVE_WIN
    DWORD wlen = 0;
    bool okay = WriteFile(m_hnd, buf, (DWORD)len, &wlen, NULL) != 0;
    writtenLen = wlen;
    return okay;
#endif
}

// ---------------------------------------------------------------------------
bool LLFile::Seek(int64_t pos)
{
#ifdef HAVE_WIN
    LARGE_INTEGER li;
    li.QuadPart = pos;
    return SetFilePointerEx(m_hnd, li, NULL, FILE_BEGIN) != 0;
#endif
}

// ---------------------------------------------------------------------------
bool LLFile::Size(int64_t& size) const
{
#ifdef HAVE_WIN
    LARGE_INTEGER li;
    if (!GetFileSizeEx(m_hnd, &li))
        return false;
    size = li.QuadPart;
    return true;
#endif
}

// ---------------------------------------------------------------------------
LLHandle LLFile::Native() const
{
#ifdef HAVE_WIN
    return m_hnd;
#endif
}
