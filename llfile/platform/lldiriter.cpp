//-----------------------------------------------------------------------------
// lldiriter - Enumerate the entries of one directory (Phase 6 helper).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#include "lldiriter.h"

#ifndef HAVE_WIN
#include "llerror.h"
#include "llfs.h"
#include "lltime.h"
#include <dirent.h>
#include <errno.h>
#include <fnmatch.h>
#include <string.h>
#include <sys/stat.h>

#ifdef __APPLE__
  #define LL_ST_ATIME(st)   (st).st_atimespec
  #define LL_ST_MTIME(st)   (st).st_mtimespec
  #define LL_ST_BTIME(st)   (st).st_birthtimespec
#else
  #define LL_ST_ATIME(st)   (st).st_atim
  #define LL_ST_MTIME(st)   (st).st_mtim
  #define LL_ST_BTIME(st)   (st).st_ctim
#endif

namespace {
// Fill entry for dirPath + name like FindNextFile: a symlink is described by
// itself (reparse point, size 0), plus the directory bit if it points to one.
void FillEntry(const std::string& dirPath, const char* name, LLFindData& entry)
{
    memset(&entry, 0, sizeof(entry));
    LLStrCopy(entry.cFileName, sizeof(entry.cFileName), name);
    const std::string path = dirPath + name;
    struct stat st;
    if (lstat(path.c_str(), &st) != 0)
    {
        entry.dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
        return;
    }
    entry.dwFileAttributes = LLFs::AttrFromStat(st, name);
    struct stat target;
    if (S_ISLNK(st.st_mode) && stat(path.c_str(), &target) == 0 && S_ISDIR(target.st_mode))
        entry.dwFileAttributes |= FILE_ATTRIBUTE_DIRECTORY;
    entry.ftCreationTime   = LLTime::FromTimespec(LL_ST_BTIME(st));
    entry.ftLastAccessTime = LLTime::FromTimespec(LL_ST_ATIME(st));
    entry.ftLastWriteTime  = LLTime::FromTimespec(LL_ST_MTIME(st));
    if (!S_ISLNK(st.st_mode) && !S_ISDIR(st.st_mode))
    {
        entry.nFileSizeHigh = (DWORD)((uint64_t)st.st_size >> 32);
        entry.nFileSizeLow  = (DWORD)st.st_size;
    }
}

// FindFirstFile wildcard: '*' and '?', "*.*" matches every name. Case-insensitive
// on macOS (default file system), case-sensitive on Linux.
bool NameMatches(const std::string& pattern, const char* name)
{
    if (pattern == "*" || pattern == "*.*")
        return true;
#ifdef __APPLE__
    const int flags = FNM_CASEFOLD;
#else
    const int flags = 0;
#endif
    return fnmatch(pattern.c_str(), name, flags) == 0;
}
}
#endif

// ---------------------------------------------------------------------------
bool LLDirIter::First(const char* pattern, LLFindData& entry)
{
    Close();
#ifdef HAVE_WIN
    m_search = FindFirstFile(pattern, &entry);
    return m_search != INVALID_HANDLE_VALUE;
#else
    // Split "dir/pattern"; a pattern without a slash lists the current directory.
    const char* slash = strrchr(pattern, '/');
    if (slash == nullptr)
    {
        m_dirPath.clear();
        m_namePattern = pattern;
    }
    else
    {
        m_dirPath.assign(pattern, (size_t)(slash - pattern) + 1);
        m_namePattern = slash + 1;
    }
    if (m_namePattern.empty())
        m_namePattern = "*";
    DIR* dir = opendir(m_dirPath.empty() ? "." : m_dirPath.c_str());
    if (dir == nullptr)
        return false;
    m_dir = dir;
    if (Next(entry))
        return true;
    if (errno == LLErrNoMoreFiles)
        errno = ENOENT;         // like FindFirstFile: ERROR_FILE_NOT_FOUND
    const int err = errno;
    Close();
    errno = err;
    return false;
#endif
}

// ---------------------------------------------------------------------------
bool LLDirIter::Next(LLFindData& entry)
{
#ifdef HAVE_WIN
    return m_search != INVALID_HANDLE_VALUE && FindNextFile(m_search, &entry) != 0;
#else
    if (m_dir == nullptr)
    {
        errno = EBADF;
        return false;
    }
    for (;;)
    {
        errno = 0;
        struct dirent* pEnt = readdir((DIR*)m_dir);
        if (pEnt == nullptr)
        {
            if (errno == 0)
                errno = LLErrNoMoreFiles;
            return false;
        }
        if (NameMatches(m_namePattern, pEnt->d_name))
        {
            FillEntry(m_dirPath, pEnt->d_name, entry);
            return true;
        }
    }
#endif
}

// ---------------------------------------------------------------------------
void LLDirIter::Close()
{
#ifdef HAVE_WIN
    if (m_search != INVALID_HANDLE_VALUE)
    {
        FindClose(m_search);
        m_search = INVALID_HANDLE_VALUE;
    }
#else
    if (m_dir != nullptr)
    {
        closedir((DIR*)m_dir);
        m_dir = nullptr;
    }
#endif
}
