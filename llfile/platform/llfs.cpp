//-----------------------------------------------------------------------------
// llfs - File system operations (Phase 6 helper).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#include "llfs.h"
#include "../llplatform.h"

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
