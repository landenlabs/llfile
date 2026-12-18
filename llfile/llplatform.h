//-----------------------------------------------------------------------------
// llplatform - Platform types and the single place <windows.h> is included.
//
// Phase 3 of multi-os-plan.md: code uses these aliases instead of Win32 type names,
// so a later POSIX build can supply its own definitions with the same field names.
//
// Author: Dennis Lang - 2026
// http://landenlabs.com/
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#pragma once

#include <cctype>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <iterator>     // std::size (replaces ARRAYSIZE)

#ifdef _WIN32
  #define HAVE_WIN
  #define byte win_byte_override  // <windows.h> byte clashes with std::byte in C++17
  #include <windows.h>
  #undef byte

  using LLFindData = WIN32_FIND_DATA;
  using LLFileTime = FILETIME;
  using LLHandle   = HANDLE;
  using LLAttr     = DWORD;   // file attribute bits
  using LLColor    = WORD;    // console color attribute

  // Native directory separator. '/' is also accepted on input (see LLPath::IsSlash).
  constexpr char        LL_DIR_CHR   = '\\';
  constexpr const char* LL_DIR_SLASH = "\\";
#else
  // Phase 7: struct LLFindData with the SAME field names (cFileName, dwFileAttributes,
  // ftCreationTime, ftLastAccessTime, ftLastWriteTime, nFileSizeHigh, nFileSizeLow),
  // LLFileTime kept as 100ns-since-1601 so all time logic is unchanged.
  #error "llplatform.h: non-Windows platform not implemented yet (Phase 7)"
#endif

// ---- Portable C-string helpers (Phase 5: replace MSVC strcpy_s/strcat_s/_stricmp) ----
// Bounded copy of at most srcLen chars; always NUL-terminates, truncates instead of the
// _s functions' invalid-parameter abort.
inline char* LLStrCopy(char* dst, size_t dstSize, const char* src, size_t srcLen = (size_t)-1)
{
    if (dstSize == 0)
        return dst;
    size_t len = 0;
    while (len < srcLen && len + 1 < dstSize && src[len] != '\0')
        len++;
    memcpy(dst, src, len);
    dst[len] = '\0';
    return dst;
}
// Bounded append; always NUL-terminates, truncates on overflow.
inline char* LLStrCat(char* dst, size_t dstSize, const char* src)
{
    size_t len = strnlen(dst, dstSize);
    if (len < dstSize)
        LLStrCopy(dst + len, dstSize - len, src);
    return dst;
}
// Case-insensitive compare (ASCII), like _stricmp / strcasecmp.
inline int LLStrICmp(const char* a, const char* b)
{
#ifdef _WIN32
    return _stricmp(a, b);
#else
    return strcasecmp(a, b);
#endif
}
inline int LLStrNICmp(const char* a, const char* b, size_t n)
{
#ifdef _WIN32
    return _strnicmp(a, b, n);
#else
    return strncasecmp(a, b, n);
#endif
}
// In-place lower/upper case (current C locale), like _strlwr_s / _strupr_s.
inline char* LLStrLower(char* s)
{
    for (char* p = s; *p; p++) *p = (char)tolower((unsigned char)*p);
    return s;
}
inline char* LLStrUpper(char* s)
{
    for (char* p = s; *p; p++) *p = (char)toupper((unsigned char)*p);
    return s;
}
// Text for errno value err, like strerror_s.
inline char* LLStrError(char* buf, size_t bufSize, int err)
{
#ifdef _WIN32
    strerror_s(buf, bufSize, err);
#else
    LLStrCopy(buf, bufSize, strerror(err));
#endif
    return buf;
}

// ---- Portable C runtime wrappers (Phase 5) ----
// fopen; returns 0 on success (like fopen_s), else errno.
inline int LLFOpen(FILE** pFile, const char* name, const char* mode)
{
#ifdef _WIN32
    return fopen_s(pFile, name, mode);
#else
    *pFile = fopen(name, mode);
    return (*pFile != nullptr) ? 0 : errno;
#endif
}
// Environment variable; returns false if not set.
inline bool LLGetEnv(const char* name, std::string& value)
{
#ifdef _WIN32
    char* pEnv = nullptr;
    size_t envSize = 0;
    if (_dupenv_s(&pEnv, &envSize, name) != 0 || pEnv == nullptr)
        return false;
    value = pEnv;
    free(pEnv);
    return true;
#else
    const char* pEnv = getenv(name);
    if (pEnv == nullptr)
        return false;
    value = pEnv;
    return true;
#endif
}
// Thread-safe localtime / gmtime (argument order of the POSIX _r versions).
inline struct tm* LLLocalTime(const time_t* t, struct tm* out)
{
#ifdef _WIN32
    return (localtime_s(out, t) == 0) ? out : nullptr;
#else
    return localtime_r(t, out);
#endif
}
inline struct tm* LLGmTime(const time_t* t, struct tm* out)
{
#ifdef _WIN32
    return (gmtime_s(out, t) == 0) ? out : nullptr;
#else
    return gmtime_r(t, out);
#endif
}
