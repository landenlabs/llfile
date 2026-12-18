//-----------------------------------------------------------------------------
// lltrash - Move a file or directory to the trash / Recycle Bin (Phase 6 helper).
//
// Windows: SHFileOperation(FO_DELETE, FOF_ALLOWUNDO).
// POSIX (Phase 7): ~/.Trash on macOS, freedesktop Trash on Linux.
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#pragma once

#include "../llplatform.h"

namespace LLTrash
{
    // Move path to the trash. isDir: path is a directory, which is only moved if
    // empty (no recursion). Returns 0 on success, -1 if the path is too long, else
    // the platform's result code.
    int Move(const char* path, bool isDir);
}
