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
