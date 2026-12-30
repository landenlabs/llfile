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
  #include <io.h>         // _mktemp_s (LLMakeTempName)
  #undef byte

  using LLFindData = WIN32_FIND_DATA;
  using LLFileTime = FILETIME;
  using LLHandle   = HANDLE;
  using LLAttr     = DWORD;   // file attribute bits
  using LLColor    = WORD;    // console color attribute

  // Native directory separator. '/' is also accepted on input (see LLPath::IsSlash).
  constexpr char        LL_DIR_CHR   = '\\';
  constexpr const char* LL_DIR_SLASH = "\\";

  // Extra stream open() argument: let other processes read/write the file while we
  // have it open (MSVC extension). Use as  in.open(path, mode LL_SH_DENYNO).
  #define LL_SH_DENYNO    , _SH_DENYNO

  // Separator between directories in PATH-like environment variables.
  constexpr const char* LL_PATH_SEP = ";";
#else
  // POSIX (macOS, Linux). The Win32 names the code still uses (DWORD, FILETIME,
  // FILE_ATTRIBUTE_*, MAX_PATH, ...) are defined here with the same widths and
  // values as on Windows, so command code compiles unchanged. LLFindData has the
  // same field names as WIN32_FIND_DATA and LLFileTime stays 100ns-since-1601, so
  // all time logic is unchanged. LLDirIter fills these from lstat().
  #define HAVE_POSIX
  #include <stdint.h>
  #include <limits.h>
  #include <strings.h>
  #include <unistd.h>
  #include <sys/types.h>
  #include <sys/stat.h>

  typedef uint32_t DWORD;
  typedef uint16_t WORD;
  typedef uint8_t  BYTE;
  typedef int32_t  BOOL;
  typedef int32_t  LONG;      // 32-bit, like Windows (not C long)
  typedef uint32_t ULONG;
  typedef uint32_t UINT;
  typedef int64_t  LONGLONG;
  typedef uint64_t ULONGLONG;
  typedef void*    HANDLE;
  typedef void*    PVOID;
  typedef wchar_t  WCHAR;
  #ifndef TRUE
    #define TRUE  1
    #define FALSE 0
  #endif

  struct FILETIME
  {
      DWORD dwLowDateTime;
      DWORD dwHighDateTime;
  };
  union LARGE_INTEGER
  {
      struct { DWORD LowPart; LONG HighPart; };
      struct { DWORD LowPart; LONG HighPart; } u;
      LONGLONG QuadPart;
  };
  union ULARGE_INTEGER
  {
      struct { DWORD LowPart; DWORD HighPart; };
      struct { DWORD LowPart; DWORD HighPart; } u;
      ULONGLONG QuadPart;
  };

  #define MAX_PATH     PATH_MAX
  #define _MAX_PATH    PATH_MAX
  #define _MAX_DRIVE   3
  #define _MAX_DIR     PATH_MAX
  #define _MAX_FNAME   NAME_MAX
  #define _MAX_EXT     NAME_MAX

  struct LLFindData
  {
      DWORD    dwFileAttributes;
      FILETIME ftCreationTime;
      FILETIME ftLastAccessTime;
      FILETIME ftLastWriteTime;
      DWORD    nFileSizeHigh;
      DWORD    nFileSizeLow;
      DWORD    dwReserved0;       // Windows: reparse tag
      DWORD    dwReserved1;
      char     cFileName[MAX_PATH];
      char     cAlternateFileName[14];
  };
  using LLFileTime = FILETIME;
  using LLHandle   = HANDLE;
  using LLAttr     = DWORD;
  using LLColor    = WORD;    // Windows console color bits, translated to ANSI by LLConsole

  #define INVALID_HANDLE_VALUE    ((HANDLE)(intptr_t)-1)
  #define MAXLONGLONG             INT64_MAX
  #define INVALID_FILE_ATTRIBUTES ((DWORD)-1)

  // File attribute bits, Windows values. POSIX mapping is done by LLDirIter / LLFs.
  #define FILE_ATTRIBUTE_READONLY             0x00000001
  #define FILE_ATTRIBUTE_HIDDEN               0x00000002
  #define FILE_ATTRIBUTE_SYSTEM               0x00000004
  #define FILE_ATTRIBUTE_DIRECTORY            0x00000010
  #define FILE_ATTRIBUTE_ARCHIVE              0x00000020
  #define FILE_ATTRIBUTE_DEVICE               0x00000040
  #define FILE_ATTRIBUTE_NORMAL               0x00000080
  #define FILE_ATTRIBUTE_TEMPORARY            0x00000100
  #define FILE_ATTRIBUTE_SPARSE_FILE          0x00000200
  #define FILE_ATTRIBUTE_REPARSE_POINT        0x00000400
  #define FILE_ATTRIBUTE_COMPRESSED           0x00000800
  #define FILE_ATTRIBUTE_OFFLINE              0x00001000
  #define FILE_ATTRIBUTE_NOT_CONTENT_INDEXED  0x00002000
  #define FILE_ATTRIBUTE_ENCRYPTED            0x00004000
  #define FILE_ATTRIBUTE_INTEGRITY_STREAM     0x00008000
  #define FILE_ATTRIBUTE_VIRTUAL              0x00010000
  #define FILE_ATTRIBUTE_NO_SCRUB_DATA        0x00020000
  #define FILE_ATTRIBUTE_RECALL_ON_OPEN       0x00040000
  #define FILE_ATTRIBUTE_PINNED               0x00080000
  #define FILE_ATTRIBUTE_UNPINNED             0x00100000
  #define FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS 0x00400000

  // LLFs::Move flags, Windows values.
  #define MOVEFILE_REPLACE_EXISTING       0x00000001
  #define MOVEFILE_COPY_ALLOWED           0x00000002
  #define MOVEFILE_DELAY_UNTIL_REBOOT     0x00000004
  #define MOVEFILE_WRITE_THROUGH          0x00000008
  #define MOVEFILE_CREATE_HARDLINK        0x00000010
  #define MOVEFILE_FAIL_IF_NOT_TRACKABLE  0x00000020

  // Console color bits, Windows values (LLColor).
  #define FOREGROUND_BLUE      0x0001
  #define FOREGROUND_GREEN     0x0002
  #define FOREGROUND_RED       0x0004
  #define FOREGROUND_INTENSITY 0x0008
  #define BACKGROUND_BLUE      0x0010
  #define BACKGROUND_GREEN     0x0020
  #define BACKGROUND_RED       0x0040
  #define BACKGROUND_INTENSITY 0x0080

  // MSVC CRT names still used by command code.
  #define _stat           stat
  #define _stat64i32      stat
  #define _S_IFREG        S_IFREG
  #define _S_IFDIR        S_IFDIR
  #define _S_IREAD        S_IRUSR     // same value as Windows (0x100)
  #define _S_IWRITE       S_IWUSR     // same value as Windows (0x80)
  #define _doserrno       errno       // CRT's OS error code; on POSIX that is errno
  #ifndef _CrtCheckMemory
  #define _CrtCheckMemory() ((int)1)  // as in a Windows release build
  #endif
  #define _strtoi64       strtoll
  #define _strtoui64      strtoull
  #define _dup2           dup2
  #define _fileno         fileno
  #define _isatty         isatty
  #define _rmdir          rmdir
  #define _mkgmtime       timegm
  #define _tzset          tzset
  #define _fsopen(name, mode, share) fopen(name, mode)

  constexpr char        LL_DIR_CHR   = '/';
  constexpr const char* LL_DIR_SLASH = "/";

  #define LL_SH_DENYNO    // POSIX files are always shared

  constexpr const char* LL_PATH_SEP = ":";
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

// Replace the trailing XXXXXX of tmpl (size includes the NUL) with a unique name,
// like _mktemp_s. POSIX creates the file (mkstemp, no race) and closes it.
// 0 on success, else an errno value.
inline int LLMakeTempName(char* tmpl, size_t size)
{
#ifdef _WIN32
    return _mktemp_s(tmpl, size);
#else
    (void)size;
    int fd = mkstemp(tmpl);
    if (fd < 0)
        return errno;
    close(fd);
    return 0;
#endif
}
