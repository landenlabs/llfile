//-----------------------------------------------------------------------------
// lltrash - Move a file or directory to the trash / Recycle Bin (Phase 6 helper).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#include "lltrash.h"
#include <string>

#ifdef HAVE_WIN
#include <shellapi.h>
#pragma comment(lib, "shell32")
#endif

// ---------------------------------------------------------------------------
int LLTrash::Move(const char* path, bool isDir)
{
#ifdef HAVE_WIN
    const size_t len = strlen(path);
    if (len + 2 >= 512)        // LL_MAX_PATH, the limit callers had
        return -1;      // Filename too long

    // pFrom is a list of NUL-terminated names ending with an extra NUL.
    std::string pathzz(path, len);
    pathzz.push_back('\0');

    SHFILEOPSTRUCT fileop;
    memset(&fileop, 0, sizeof(fileop));
    fileop.wFunc = FO_DELETE;
    fileop.fFlags = FOF_ALLOWUNDO | FOF_SILENT | FOF_NOCONFIRMATION | FOF_NOERRORUI
        | (isDir ? FOF_NORECURSION : FOF_FILESONLY);
    fileop.pFrom = pathzz.c_str();
    return SHFileOperation(&fileop);
#endif
}
