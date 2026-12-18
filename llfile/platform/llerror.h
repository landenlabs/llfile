//-----------------------------------------------------------------------------
// llerror - Platform error codes and messages (Phase 6 helper).
//
// Windows: wraps GetLastError / SetLastError / FormatMessage 1:1.
// POSIX (Phase 7): errno / strerror, with the LLErr* constants mapped to errno values.
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#pragma once

#include "../llplatform.h"
#include <string>

#ifdef HAVE_WIN
using LLErr = DWORD;        // native error code

// Error codes the portable code tests for.
constexpr LLErr LLErrNone              = ERROR_SUCCESS;
constexpr LLErr LLErrFileNotFound      = ERROR_FILE_NOT_FOUND;
constexpr LLErr LLErrPathNotFound      = ERROR_PATH_NOT_FOUND;
constexpr LLErr LLErrAccessDenied      = ERROR_ACCESS_DENIED;
constexpr LLErr LLErrAlreadyExists     = ERROR_ALREADY_EXISTS;
constexpr LLErr LLErrSharingViolation  = ERROR_SHARING_VIOLATION;
constexpr LLErr LLErrNoMoreFiles       = ERROR_NO_MORE_FILES;
constexpr LLErr LLErrInvalidName       = ERROR_INVALID_NAME;
constexpr LLErr LLErrInvalidParameter  = ERROR_INVALID_PARAMETER;
constexpr LLErr LLErrTimeout           = ERROR_TIMEOUT;
constexpr LLErr LLErrNoMemory          = ERROR_NOT_ENOUGH_SERVER_MEMORY;  // CreateFile on huge files
#endif

namespace LLError
{
    // Error code of the last failed platform call on this thread.
    inline LLErr Last()
    {
#ifdef HAVE_WIN
        return GetLastError();
#endif
    }
    inline void SetLast(LLErr err)
    {
#ifdef HAVE_WIN
        SetLastError(err);
#endif
    }

    // One-line message for err followed by a space, "" for success,
    // "Error <n> " if the system has no text for it.
    std::string Message(LLErr err);
}
