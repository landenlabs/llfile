//-----------------------------------------------------------------------------
// llfs - File system operations (Phase 6 helper).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#include "llfs.h"
#include "../llplatform.h"
#include "lltime.h"

#ifdef HAVE_WIN
#include <io.h>         // _chmod
#else
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include <vector>

// stat() time field names differ between macOS and Linux.
#ifdef __APPLE__
  #define LL_ST_ATIME(st)   (st).st_atimespec
  #define LL_ST_MTIME(st)   (st).st_mtimespec
  #define LL_ST_BTIME(st)   (st).st_birthtimespec
#else
  #define LL_ST_ATIME(st)   (st).st_atim
  #define LL_ST_MTIME(st)   (st).st_mtim
  #define LL_ST_BTIME(st)   (st).st_ctim      // Linux: no birth time in stat (statx later)
#endif
#endif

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
#else
namespace {
// write() all of buf, retrying on EINTR and short writes.
bool WriteAll(int fd, const char* buf, size_t len)
{
    while (len > 0)
    {
        ssize_t n = write(fd, buf, len);
        if (n < 0)
        {
            if (errno == EINTR)
                continue;
            return false;
        }
        buf += n;
        len -= (size_t)n;
    }
    return true;
}

// Copy a symlink itself.
bool CopySymlink(const char* src, const char* dst, bool failIfExists)
{
    std::vector<char> target(PATH_MAX + 1);
    ssize_t len = readlink(src, target.data(), target.size() - 1);
    if (len < 0)
        return false;
    target[(size_t)len] = '\0';
    if (!failIfExists)
        unlink(dst);
    return symlink(target.data(), dst) == 0;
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
#else
    const bool failIfExists = (flags & LLCopyFailIfExists) != 0;
    struct stat st;
    if ((flags & LLCopySymlink) && lstat(src, &st) == 0 && S_ISLNK(st.st_mode))
        return CopySymlink(src, dst, failIfExists);

    int in = open(src, O_RDONLY);
    if (in < 0)
        return false;
    if (fstat(in, &st) != 0 || S_ISDIR(st.st_mode))
    {
        int err = S_ISDIR(st.st_mode) ? EISDIR : errno;
        close(in);
        errno = err;
        return false;
    }
    int outFlags = O_WRONLY | O_CREAT | O_TRUNC | (failIfExists ? O_EXCL : 0);
    int out = open(dst, outFlags, st.st_mode & 07777);
    if (out < 0)
    {
        int err = errno;
        close(in);
        errno = err;
        return false;
    }

    bool okay = true;
    bool quiet = (progressCb == nullptr);
    const int64_t total = st.st_size;
    int64_t copied = 0;
    std::vector<char> buf(1 << 20);
    for (;;)
    {
        if (pCancel != nullptr && *pCancel != 0)
        {
            okay = false;
            errno = ECANCELED;
            break;
        }
        ssize_t n = read(in, buf.data(), buf.size());
        if (n < 0)
        {
            if (errno == EINTR)
                continue;
            okay = false;
            break;
        }
        if (n == 0)
            break;
        if (!WriteAll(out, buf.data(), (size_t)n))
        {
            okay = false;
            break;
        }
        copied += n;
        if (!quiet)
        {
            LLProgress next = progressCb(total, copied, data);
            if (next == LLProgressQuiet)
                quiet = true;
            else if (next == LLProgressCancel)
            {
                okay = false;
                errno = ECANCELED;
                break;
            }
        }
    }

    int err = errno;
    if (okay)
    {
        // Same as CopyFile: keep permissions and times.
        fchmod(out, st.st_mode & 07777);
        struct timespec times[2] = { LL_ST_ATIME(st), LL_ST_MTIME(st) };
        futimens(out, times);
    }
    close(in);
    if (close(out) != 0 && okay)
    {
        okay = false;
        err = errno;
    }
    if (!okay)
    {
        unlink(dst);
        errno = err;
    }
    return okay;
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
#else
    memset(&info, 0, sizeof(info));
    struct stat st;
    if (stat(path, &st) != 0)
        return false;
    if (!allowDirs && S_ISDIR(st.st_mode))
    {
        errno = EISDIR;
        return false;
    }
    const char* name = strrchr(path, '/');
    info.dwFileAttributes     = AttrFromStat(st, name ? name + 1 : path);
    info.ftCreationTime       = LLTime::FromTimespec(LL_ST_BTIME(st));
    info.ftLastAccessTime     = LLTime::FromTimespec(LL_ST_ATIME(st));
    info.ftLastWriteTime      = LLTime::FromTimespec(LL_ST_MTIME(st));
    info.dwVolumeSerialNumber = (DWORD)st.st_dev;
    info.nFileSizeHigh        = (DWORD)((uint64_t)st.st_size >> 32);
    info.nFileSizeLow         = (DWORD)st.st_size;
    info.nNumberOfLinks       = (DWORD)st.st_nlink;
    info.nFileIndexHigh       = (DWORD)((uint64_t)st.st_ino >> 32);
    info.nFileIndexLow        = (DWORD)st.st_ino;
    return true;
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
#else
    struct timespec times[2];
    times[0].tv_sec = 0;
    times[0].tv_nsec = UTIME_OMIT;          // keep access time
    times[1] = LLTime::ToTimespec(utcTime);
    return utimensat(AT_FDCWD, path, times, 0) == 0;
#endif
}

// ---------------------------------------------------------------------------
#ifndef HAVE_WIN
LLAttr LLFs::AttrFromStat(const struct stat& st, const char* name)
{
    LLAttr attr = 0;
    if (S_ISDIR(st.st_mode))
        attr |= FILE_ATTRIBUTE_DIRECTORY;
    else if (S_ISLNK(st.st_mode))
        attr |= FILE_ATTRIBUTE_REPARSE_POINT;
    else if (!S_ISREG(st.st_mode))
        attr |= FILE_ATTRIBUTE_DEVICE;      // char/block device, fifo, socket
    if ((st.st_mode & S_IWUSR) == 0 && !S_ISLNK(st.st_mode))
        attr |= FILE_ATTRIBUTE_READONLY;
    if (name != nullptr && name[0] == '.' && name[1] != '\0'
            && !(name[1] == '.' && name[2] == '\0'))
        attr |= FILE_ATTRIBUTE_HIDDEN;
#ifdef UF_HIDDEN
    if (st.st_flags & UF_HIDDEN)
        attr |= FILE_ATTRIBUTE_HIDDEN;
#endif
    if (attr == 0)
        attr = FILE_ATTRIBUTE_NORMAL;
    return attr;
}
#endif

// ---------------------------------------------------------------------------
LLAttr LLFs::GetAttributes(const char* path)
{
#ifdef HAVE_WIN
    return GetFileAttributes(path);
#else
    struct stat st;
    if (lstat(path, &st) != 0)
        return INVALID_FILE_ATTRIBUTES;
    const char* name = strrchr(path, '/');
    LLAttr attr = AttrFromStat(st, name ? name + 1 : path);
    // Like Windows, a symlink to a directory also has the directory bit.
    struct stat target;
    if (S_ISLNK(st.st_mode) && stat(path, &target) == 0 && S_ISDIR(target.st_mode))
        attr |= FILE_ATTRIBUTE_DIRECTORY;
    return attr;
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::SetAttributes(const char* path, LLAttr attr)
{
#ifdef HAVE_WIN
    return SetFileAttributes(path, attr) != 0;
#else
    // Only read-only (write permission) and, on macOS, hidden map to POSIX.
    struct stat st;
    if (stat(path, &st) != 0)
        return false;
    mode_t mode = st.st_mode & 07777;
    if (attr & FILE_ATTRIBUTE_READONLY)
        mode &= ~(mode_t)(S_IWUSR | S_IWGRP | S_IWOTH);
    else
        mode |= S_IWUSR;
    if (mode != (st.st_mode & 07777) && chmod(path, mode) != 0)
        return false;
#ifdef UF_HIDDEN
    unsigned newFlags = (attr & FILE_ATTRIBUTE_HIDDEN)
        ? (st.st_flags | UF_HIDDEN) : (st.st_flags & ~UF_HIDDEN);
    if (newFlags != st.st_flags && chflags(path, newFlags) != 0)
        return false;
#endif
    return true;
#endif
}

// ---------------------------------------------------------------------------
#ifndef HAVE_WIN
namespace {
// Lexical absolute path like GetFullPathName: the path doesn't have to exist,
// "." and ".." are resolved, symlinks are not.
std::string MakeFullPath(const char* path)
{
    std::string in;
    if (path[0] != '/')
    {
        char cwd[PATH_MAX];
        if (getcwd(cwd, sizeof(cwd)) == nullptr)
            return std::string();
        in = cwd;
        in += '/';
    }
    in += path;

    std::vector<std::string> parts;
    size_t pos = 0;
    while (pos <= in.size())
    {
        size_t end = in.find('/', pos);
        if (end == std::string::npos)
            end = in.size();
        std::string part = in.substr(pos, end - pos);
        if (part == "..")
        {
            if (!parts.empty())
                parts.pop_back();
        }
        else if (!part.empty() && part != ".")
            parts.push_back(part);
        pos = end + 1;
    }
    std::string full;
    for (const std::string& part : parts)
        full += "/" + part;
    if (full.empty())
        full = "/";
    // Keep a trailing slash, as GetFullPathName does.
    if (in.size() > 1 && in.back() == '/' && full.back() != '/')
        full += '/';
    return full;
}
}
#endif

bool LLFs::FullPath(const char* path, char* buf, size_t bufSize)
{
#ifdef HAVE_WIN
    DWORD len = GetFullPathName(path, (DWORD)bufSize, buf, NULL);
    return len != 0 && len < bufSize;
#else
    std::string full = MakeFullPath(path);
    if (full.empty() || full.size() >= bufSize)
        return false;
    memcpy(buf, full.c_str(), full.size() + 1);
    return true;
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
#else
    return MakeFullPath(path);
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::CurrentDir(char* buf, size_t bufSize)
{
#ifdef HAVE_WIN
    DWORD len = GetCurrentDirectory((DWORD)bufSize, buf);
    return len != 0 && len < bufSize;
#else
    return getcwd(buf, bufSize) != nullptr;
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
#else
    char cwd[PATH_MAX];
    return (getcwd(cwd, sizeof(cwd)) != nullptr) ? std::string(cwd) : std::string();
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::SetCurrentDir(const char* path)
{
#ifdef HAVE_WIN
    return SetCurrentDirectory(path) != 0;
#else
    return chdir(path) == 0;
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::MakeDir(const char* path)
{
#ifdef HAVE_WIN
    return CreateDirectory(path, NULL) != 0;
#else
    return mkdir(path, 0777) == 0;
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::Move(const char* src, const char* dst, uint32_t moveFlags)
{
#ifdef HAVE_WIN
    return MoveFileEx(src, dst, moveFlags) != 0;
#else
    if ((moveFlags & MOVEFILE_DELAY_UNTIL_REBOOT) != 0 || dst == nullptr)
    {
        errno = ENOTSUP;        // no delete/rename at reboot on POSIX
        return false;
    }
    // rename() replaces an existing file; MoveFileEx only does with REPLACE_EXISTING.
    struct stat st;
    if ((moveFlags & MOVEFILE_REPLACE_EXISTING) == 0 && lstat(dst, &st) == 0)
    {
        errno = EEXIST;
        return false;
    }
    if (moveFlags & MOVEFILE_CREATE_HARDLINK)
    {
        if ((moveFlags & MOVEFILE_REPLACE_EXISTING) && unlink(dst) != 0 && errno != ENOENT)
            return false;
        return link(src, dst) == 0;
    }
    if (rename(src, dst) == 0)
        return true;
    if (errno != EXDEV || (moveFlags & MOVEFILE_COPY_ALLOWED) == 0)
        return false;
    // Different file system: copy, then delete the source (files only, like MoveFileEx).
    if (!Copy(src, dst, nullptr, nullptr, nullptr, LLCopySymlink))
        return false;
    return unlink(src) == 0;
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::Delete(const char* path)
{
#ifdef HAVE_WIN
    return DeleteFile(path) != 0;
#else
    return unlink(path) == 0;
#endif
}

// ---------------------------------------------------------------------------
int LLFs::Chmod(const char* path, int mode)
{
#ifdef HAVE_WIN
    return _chmod(path, mode);
#else
    struct stat st;
    if (stat(path, &st) != 0)
        return -1;
    mode_t newMode = st.st_mode & 07777;
    if (mode & _S_IWRITE)
        newMode |= S_IWUSR;
    else
        newMode &= ~(mode_t)(S_IWUSR | S_IWGRP | S_IWOTH);
    return chmod(path, newMode);
#endif
}

// ---------------------------------------------------------------------------
bool LLFs::TempFileName(const char* dir, char* buf, size_t bufSize)
{
#ifdef HAVE_WIN
    // GetTempFileName needs MAX_PATH chars in buf.
    char tmp[MAX_PATH];
    if (GetTempFileNameA(dir, "", 0, tmp) == 0)
        return false;
    LLStrCopy(buf, bufSize, tmp);
    return true;
#else
    std::string pattern = std::string(dir) + "llXXXXXX";
    if (pattern.size() >= bufSize)
    {
        errno = ENAMETOOLONG;
        return false;
    }
    memcpy(buf, pattern.c_str(), pattern.size() + 1);
    int fd = mkstemp(buf);
    if (fd < 0)
        return false;
    close(fd);
    return true;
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
    case eWriteCreate:
        access = GENERIC_WRITE;
        share = 0;
        disposition = OPEN_ALWAYS;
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
#else
    int flags;
    switch (mode)
    {
    case eAppend:        flags = O_WRONLY | O_CREAT | O_APPEND; break;
    case eWriteExisting: flags = O_WRONLY; break;
    case eWriteCreate:   flags = O_WRONLY | O_CREAT; break;
    default:             flags = O_RDONLY; break;
    }
    m_fd = open(path, flags, 0666);
    m_owned = true;
#ifdef POSIX_FADV_SEQUENTIAL
    if (m_fd >= 0 && (hints & eSequential))
        posix_fadvise(m_fd, 0, 0, POSIX_FADV_SEQUENTIAL);
#endif
    return m_fd >= 0;
#endif
}

// ---------------------------------------------------------------------------
void LLFile::OpenStdIn()
{
    Close();
#ifdef HAVE_WIN
    m_hnd = GetStdHandle(STD_INPUT_HANDLE);
#else
    m_fd = STDIN_FILENO;
#endif
    m_owned = false;
}

// ---------------------------------------------------------------------------
void LLFile::OpenStdOut()
{
    Close();
#ifdef HAVE_WIN
    m_hnd = GetStdHandle(STD_OUTPUT_HANDLE);
#else
    m_fd = STDOUT_FILENO;
#endif
    m_owned = false;
}

// ---------------------------------------------------------------------------
bool LLFile::IsOpen() const
{
#ifdef HAVE_WIN
    return m_hnd != INVALID_HANDLE_VALUE && m_hnd != NULL;
#else
    return m_fd >= 0;
#endif
}

// ---------------------------------------------------------------------------
void LLFile::Close()
{
#ifdef HAVE_WIN
    if (m_owned && IsOpen())
        CloseHandle(m_hnd);
    m_hnd = INVALID_HANDLE_VALUE;
#else
    if (m_owned && IsOpen())
        close(m_fd);
    m_fd = -1;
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
#else
    ssize_t n;
    do {
        n = read(m_fd, buf, len);
    } while (n < 0 && errno == EINTR);
    readLen = (n > 0) ? (size_t)n : 0;
    return n >= 0;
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
#else
    writtenLen = 0;
    const char* ptr = (const char*)buf;
    while (writtenLen < len)
    {
        ssize_t n = write(m_fd, ptr + writtenLen, len - writtenLen);
        if (n < 0)
        {
            if (errno == EINTR)
                continue;
            return false;
        }
        writtenLen += (size_t)n;
    }
    return true;
#endif
}

// ---------------------------------------------------------------------------
bool LLFile::Seek(int64_t pos)
{
#ifdef HAVE_WIN
    LARGE_INTEGER li;
    li.QuadPart = pos;
    return SetFilePointerEx(m_hnd, li, NULL, FILE_BEGIN) != 0;
#else
    return lseek(m_fd, (off_t)pos, SEEK_SET) != (off_t)-1;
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
#else
    struct stat st;
    if (fstat(m_fd, &st) != 0)
        return false;
    size = st.st_size;
    return true;
#endif
}

// ---------------------------------------------------------------------------
LLHandle LLFile::Native() const
{
#ifdef HAVE_WIN
    return m_hnd;
#else
    return (LLHandle)(intptr_t)m_fd;
#endif
}
