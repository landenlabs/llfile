//-----------------------------------------------------------------------------
// lltime - File time conversions (Phase 6 helper).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#include "lltime.h"

#ifndef HAVE_WIN
#include <time.h>
#include <errno.h>

namespace {
// Broken-down time from struct tm plus milliseconds.
void FromTm(const struct tm& tm, unsigned msec, LLSysTime& st)
{
    st.wYear         = (WORD)(tm.tm_year + 1900);
    st.wMonth        = (WORD)(tm.tm_mon + 1);
    st.wDayOfWeek    = (WORD)tm.tm_wday;
    st.wDay          = (WORD)tm.tm_mday;
    st.wHour         = (WORD)tm.tm_hour;
    st.wMinute       = (WORD)tm.tm_min;
    st.wSecond       = (WORD)tm.tm_sec;
    st.wMilliseconds = (WORD)msec;
}

// File time -> Unix seconds and milliseconds (floor, also before 1970).
bool ToUnix(const LLFileTime& ft, time_t& secs, unsigned& msec)
{
    const int64_t ticks = LLTime::ToTicks(ft);
    if (ticks < 0)
        return false;           // FileTimeToSystemTime fails for >= 0x8000000000000000
    int64_t rel = ticks - LLTime::sUnixEpochTicks;
    int64_t s = rel / LLTime::sTicksPerSecond;
    int64_t rem = rel % LLTime::sTicksPerSecond;
    if (rem < 0) { rem += LLTime::sTicksPerSecond; s--; }
    secs = (time_t)s;
    msec = (unsigned)(rem / 10000);
    return true;
}
}
#endif

// ---------------------------------------------------------------------------
LLFileTime LLTime::NowUtc()
{
    LLFileTime ft;
#ifdef HAVE_WIN
    GetSystemTimeAsFileTime(&ft);
#else
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ft = FromTimespec(ts);
#endif
    return ft;
}

// ---------------------------------------------------------------------------
uint32_t LLTime::TickMsec()
{
#ifdef HAVE_WIN
    return GetTickCount();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
#endif
}

// ---------------------------------------------------------------------------
void LLTime::SleepMsec(uint32_t msec)
{
#ifdef HAVE_WIN
    ::Sleep(msec);
#else
    struct timespec ts;
    ts.tv_sec = msec / 1000;
    ts.tv_nsec = (long)(msec % 1000) * 1000000L;
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR)
        ;
#endif
}

// ---------------------------------------------------------------------------
bool LLTime::ToSystemTime(const LLFileTime& utcFT, LLSysTime& utcST)
{
#ifdef HAVE_WIN
    return FileTimeToSystemTime(&utcFT, &utcST) != 0;
#else
    time_t secs;
    unsigned msec;
    struct tm tm;
    if (!ToUnix(utcFT, secs, msec) || gmtime_r(&secs, &tm) == nullptr)
        return false;
    FromTm(tm, msec, utcST);
    return true;
#endif
}

// ---------------------------------------------------------------------------
bool LLTime::FromSystemTime(const LLSysTime& utcST, LLFileTime& utcFT)
{
#ifdef HAVE_WIN
    return SystemTimeToFileTime(&utcST, &utcFT) != 0;
#else
    if (utcST.wMonth < 1 || utcST.wMonth > 12 || utcST.wDay < 1 || utcST.wDay > 31
            || utcST.wHour > 23 || utcST.wMinute > 59 || utcST.wSecond > 59
            || utcST.wMilliseconds > 999 || utcST.wYear < 1601)
    {
        errno = EINVAL;
        return false;
    }
    struct tm tm = {};
    tm.tm_year = utcST.wYear - 1900;
    tm.tm_mon  = utcST.wMonth - 1;
    tm.tm_mday = utcST.wDay;
    tm.tm_hour = utcST.wHour;
    tm.tm_min  = utcST.wMinute;
    tm.tm_sec  = utcST.wSecond;
    const time_t secs = timegm(&tm);
    utcFT = FromTicks((int64_t)secs * sTicksPerSecond + (int64_t)utcST.wMilliseconds * 10000
        + sUnixEpochTicks);
    return true;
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
#else
    // localtime_r uses the time zone rules for that date (DST aware).
    time_t secs;
    unsigned msec;
    struct tm tm;
    if (!ToUnix(utcFT, secs, msec) || localtime_r(&secs, &tm) == nullptr)
        return false;
    FromTm(tm, msec, localST);
    return true;
#endif
}
