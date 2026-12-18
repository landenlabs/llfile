//-----------------------------------------------------------------------------
// lltime - File time conversions (Phase 6 helper).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#include "lltime.h"

// ---------------------------------------------------------------------------
LLFileTime LLTime::NowUtc()
{
    LLFileTime ft;
#ifdef HAVE_WIN
    GetSystemTimeAsFileTime(&ft);
#endif
    return ft;
}

// ---------------------------------------------------------------------------
bool LLTime::ToSystemTime(const LLFileTime& utcFT, LLSysTime& utcST)
{
#ifdef HAVE_WIN
    return FileTimeToSystemTime(&utcFT, &utcST) != 0;
#endif
}

// ---------------------------------------------------------------------------
bool LLTime::FromSystemTime(const LLSysTime& utcST, LLFileTime& utcFT)
{
#ifdef HAVE_WIN
    return SystemTimeToFileTime(&utcST, &utcFT) != 0;
#endif
}

// ---------------------------------------------------------------------------
bool LLTime::ToLocalSystemTime(const LLFileTime& utcFT, LLSysTime& localST)
{
#ifdef HAVE_WIN
    // FileTimeToLocalFileTime applies the current UTC offset, so a summer date
    // viewed in winter would be off by an hour. Convert via the time zone rules instead.
    SYSTEMTIME utcST;
    return FileTimeToSystemTime(&utcFT, &utcST) &&
        SystemTimeToTzSpecificLocalTime(NULL, &utcST, &localST);
#endif
}
