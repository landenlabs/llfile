//-----------------------------------------------------------------------------
// llerror - Platform error codes and messages (Phase 6 helper).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#include "llerror.h"

// ---------------------------------------------------------------------------
std::string LLError::Message(LLErr error)
{
    std::string errMsg;
    if (error != 0)
    {
#ifdef HAVE_WIN
        LPTSTR pszMessage = NULL;
        DWORD len = FormatMessage(
            FORMAT_MESSAGE_ALLOCATE_BUFFER |
            FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS,
            NULL,
            error,
            MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
            (LPTSTR)&pszMessage,
            0, NULL );

        if (len == 0 || pszMessage == NULL)
        {
            // Unknown error number: pszMessage was used uninitialized.
            errMsg = "Error " + std::to_string(error);
        }
        else
        {
            errMsg = pszMessage;
            LocalFree(pszMessage);
        }
#else
        if (error == LLErrNoMoreFiles)
            errMsg = "There are no more files.";
        else
        {
            const char* msg = strerror(error);
            errMsg = (msg != nullptr && *msg != '\0') ? msg : ("Error " + std::to_string(error));
        }
#endif
        // Trim at the first line break; resize(npos) threw when there was no '\r'.
        size_t eolPos = errMsg.find_first_of("\r\n");
        if (eolPos != std::string::npos)
            errMsg.resize(eolPos);
        errMsg.append(" ");
    }
    return errMsg;
}
