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

namespace LLFs
{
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
}
