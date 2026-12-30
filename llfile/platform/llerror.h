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
#else
using LLErr = int;          // errno
constexpr LLErr LLErrNone              = 0;
constexpr LLErr LLErrFileNotFound      = ENOENT;
constexpr LLErr LLErrPathNotFound      = ENOENT;     // POSIX doesn't tell file and parent apart
constexpr LLErr LLErrAccessDenied      = EACCES;
constexpr LLErr LLErrAlreadyExists     = EEXIST;
constexpr LLErr LLErrSharingViolation  = EBUSY;
constexpr LLErr LLErrNoMoreFiles       = 100001;     // not an errno value; set by LLDirIter at the end
constexpr LLErr LLErrInvalidName       = EINVAL;
constexpr LLErr LLErrInvalidParameter  = EINVAL;
constexpr LLErr LLErrTimeout           = ETIMEDOUT;
constexpr LLErr LLErrNoMemory          = ENOMEM;
constexpr LLErr LLErrNotSupported      = ENOTSUP;    // feature not available on this platform
#endif

namespace LLError
{
    // Error code of the last failed platform call on this thread.
    inline LLErr Last()
    {
#ifdef HAVE_WIN
        return GetLastError();
#else
        return errno;
#endif
    }
    inline void SetLast(LLErr err)
    {
#ifdef HAVE_WIN
        SetLastError(err);
#else
        errno = err;
#endif
    }

    // One-line message for err followed by a space, "" for success,
    // "Error <n> " if the system has no text for it.
    std::string Message(LLErr err);
}
