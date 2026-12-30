//-----------------------------------------------------------------------------
// lldiriter - Enumerate the entries of one directory (Phase 6 helper).
//
// Entries are LLFindData (cFileName, dwFileAttributes, ft*Time, nFileSize*),
// including "." and "..". Order is whatever the file system returns.
//
// Windows: FindFirstFile / FindNextFile / FindClose with a "dir\*" pattern.
// POSIX (Phase 7): opendir / readdir + lstat, pattern matched by the caller.
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#pragma once

#include "../llplatform.h"

class LLDirIter
{
public:
    LLDirIter() = default;
    ~LLDirIter() { Close(); }
    LLDirIter(const LLDirIter&) = delete;
    LLDirIter& operator=(const LLDirIter&) = delete;

    // Start listing pattern (a directory followed by "\*"); fills the first entry.
    // Returns false (see LLError::Last) if the directory can't be read.
    bool First(const char* pattern, LLFindData& entry);
    // Next entry; false at the end (LLError::Last() == LLErrNoMoreFiles) or on error.
    bool Next(LLFindData& entry);
    void Close();

private:
#ifdef HAVE_WIN
    HANDLE m_search = INVALID_HANDLE_VALUE;
#else
    void*       m_dir = nullptr;    // DIR*
    std::string m_dirPath;          // directory part of the pattern, with trailing slash
    std::string m_namePattern;      // file part of the pattern ("*" for all)
#endif
};
