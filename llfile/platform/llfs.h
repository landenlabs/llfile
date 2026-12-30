//-----------------------------------------------------------------------------
// llfs - File system operations (Phase 6 helper).
//
// Attribute bits keep the Windows FILE_ATTRIBUTE_* layout and move flags the
// MOVEFILE_* values on every platform; POSIX (Phase 7) maps them from stat()
// and implements the flags it can.
//
// Windows: wraps Get/SetFileAttributes, GetFullPathName, Get/SetCurrentDirectory,
//          CreateDirectory, MoveFileEx, DeleteFile 1:1.
// POSIX (Phase 7): stat/chmod, realpath, getcwd/chdir, mkdir, rename/link, unlink.
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#pragma once

#include "../llplatform.h"
#include <stddef.h>
#include <stdint.h>
#include <string>

#ifdef HAVE_WIN
// Attributes, times, size, link count, volume and file index of an open file.
// Phase 7 supplies a struct with the same field names.
using LLFileInfo = BY_HANDLE_FILE_INFORMATION;
#else
// Same field names as BY_HANDLE_FILE_INFORMATION, filled from stat():
// volume serial = st_dev, file index = st_ino, links = st_nlink.
struct LLFileInfo
{
    DWORD    dwFileAttributes;
    FILETIME ftCreationTime;
    FILETIME ftLastAccessTime;
    FILETIME ftLastWriteTime;
    DWORD    dwVolumeSerialNumber;
    DWORD    nFileSizeHigh;
    DWORD    nFileSizeLow;
    DWORD    nNumberOfLinks;
    DWORD    nFileIndexHigh;
    DWORD    nFileIndexLow;
};
#endif

// Copy progress: what the callback wants next.
enum LLProgress { LLProgressContinue, LLProgressQuiet /* no more callbacks */, LLProgressCancel };
// Called during a copy with the total size and the bytes copied so far.
typedef LLProgress (*LLProgressCb)(int64_t totalSize, int64_t copiedSize, void* data);

// LLFs::Copy flags
constexpr unsigned LLCopyFailIfExists = 1;   // don't replace an existing destination
constexpr unsigned LLCopySymlink      = 2;   // copy a symlink itself, not its target

namespace LLFs
{
    // Copy src to dst (data, attributes, times). progressCb may be null. Setting
    // *pCancel non-zero during the copy cancels it.
    bool Copy(const char* src, const char* dst, LLProgressCb progressCb, void* data,
        int* pCancel, unsigned flags);

    // Information about a file or directory. On failure returns false and zeroes info.
    // allowDirs=false fails for directories (GetFileId relies on that, see dirscan).
    bool GetFileInfo(const char* path, LLFileInfo& info, bool allowDirs = true);

    // Set the last-write time.
    bool SetModTime(const char* path, const LLFileTime& utcTime);

    // Attributes of path, INVALID_FILE_ATTRIBUTES if it doesn't exist.
    LLAttr GetAttributes(const char* path);
    bool SetAttributes(const char* path, LLAttr attr);

    // Absolute form of path; false (buf unchanged) on failure.
    bool FullPath(const char* path, char* buf, size_t bufSize);
    // Absolute form of path, "" on failure.
    std::string FullPath(const char* path);

    // Current working directory; false on failure.
    bool CurrentDir(char* buf, size_t bufSize);
    std::string CurrentDir();
    bool SetCurrentDir(const char* path);

    // Create one directory (parent must exist).
    bool MakeDir(const char* path);

    // Move / rename src to dst with MOVEFILE_* flags. With MOVEFILE_DELAY_UNTIL_REBOOT
    // and dst == nullptr, src is deleted at the next reboot.
    bool Move(const char* src, const char* dst, uint32_t moveFlags);

    // Delete a file.
    bool Delete(const char* path);

    // Change permission like the CRT _chmod: mode is _S_IREAD (make read-only) or
    // _S_IWRITE / _S_IREAD|_S_IWRITE (make writable). 0 on success, -1 (errno) on error.
    // POSIX: only the write bits change, read/execute bits are kept.
    int Chmod(const char* path, int mode);

    // Create a new, empty file with a unique name in dir (dir ends with a slash or is
    // empty for the current directory) and return its path in buf. false on failure.
    bool TempFileName(const char* dir, char* buf, size_t bufSize);

#ifndef HAVE_WIN
    // Windows-style attribute bits for a POSIX file: directory, reparse point (symlink),
    // device, read-only (no owner write), hidden (leading '.', macOS UF_HIDDEN),
    // NORMAL when nothing else applies. name is the entry name, may be null.
    LLAttr AttrFromStat(const struct stat& st, const char* name);
#endif
}

// ---------------------------------------------------------------------------
// Unbuffered file for raw reads and writes (compare, append, overwrite).
// Windows: CreateFile / ReadFile / WriteFile / SetFilePointerEx / GetFileSizeEx.
class LLFile
{
public:
    enum Mode
    {
        eRead,              // existing file, read only, others may read/write/delete
        eAppend,            // open or create, every write goes to the end
        eWriteExisting,     // existing file, write from the start
        eWriteCreate        // open or create, write from the start, not truncated, not shared
    };
    enum Hint { eNoHint = 0, eSequential = 1, ePosixNames = 2 };

    LLFile() = default;
    ~LLFile() { Close(); }
    LLFile(const LLFile&) = delete;
    LLFile& operator=(const LLFile&) = delete;

    // Returns false (see LLError::Last) on failure.
    bool Open(const char* path, Mode mode, unsigned hints = eNoHint);
    // Use stdin / stdout; not closed by Close().
    void OpenStdIn();
    void OpenStdOut();

    bool IsOpen() const;
    void Close();

    // readLen 0 at end of file.
    bool Read(void* buf, size_t len, size_t& readLen);
    bool Write(const void* buf, size_t len, size_t& writtenLen);
    // Move to absolute position.
    bool Seek(int64_t pos);
    bool Size(int64_t& size) const;

    // Native handle for Windows-only callers (progress callbacks).
    LLHandle Native() const;

private:
#ifdef HAVE_WIN
    HANDLE m_hnd = INVALID_HANDLE_VALUE;
#else
    int    m_fd = -1;
#endif
    bool   m_owned = false;
};
