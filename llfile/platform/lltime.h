//-----------------------------------------------------------------------------
// lltime - File time conversions (Phase 6 helper).
//
// LLFileTime is kept as 100ns ticks since 1601-01-01 UTC on every platform, so all
// time arithmetic is unchanged. LLSysTime is the broken-down form (wYear, wMonth,
// wDay, wHour, wMinute, wSecond, wMilliseconds, wDayOfWeek).
//
// Windows: wraps GetSystemTime / FileTimeToSystemTime / SystemTimeToFileTime /
//          SystemTimeToTzSpecificLocalTime / CompareFileTime 1:1.
// POSIX (Phase 7): timespec <-> ticks, gmtime_r / localtime_r.
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#pragma once

#include "../llplatform.h"
#include <stdint.h>
#include <time.h>

#ifdef HAVE_WIN
using LLSysTime = SYSTEMTIME;
#else
// Same field names and widths as SYSTEMTIME.
struct LLSysTime
{
    WORD wYear;
    WORD wMonth;
    WORD wDayOfWeek;
    WORD wDay;
    WORD wHour;
    WORD wMinute;
    WORD wSecond;
    WORD wMilliseconds;
};
#endif

namespace LLTime
{
    // Ticks (100ns) between 1601-01-01 and 1970-01-01.
    constexpr int64_t sUnixEpochTicks = 116444736000000000LL;
    constexpr int64_t sTicksPerSecond = 10000000LL;

    inline int64_t ToTicks(const LLFileTime& ft)
    {
        return (int64_t)(((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime);
    }
    inline LLFileTime FromTicks(int64_t ticks)
    {
        LLFileTime ft;
        ft.dwLowDateTime  = (uint32_t)ticks;
        ft.dwHighDateTime = (uint32_t)((uint64_t)ticks >> 32);
        return ft;
    }

#ifndef HAVE_WIN
    // POSIX timespec (since 1970) <-> file time (100ns since 1601).
    inline LLFileTime FromTimespec(const struct timespec& ts)
    {
        return FromTicks((int64_t)ts.tv_sec * sTicksPerSecond + ts.tv_nsec / 100 + sUnixEpochTicks);
    }
    inline struct timespec ToTimespec(const LLFileTime& ft)
    {
        const int64_t ticks = ToTicks(ft) - sUnixEpochTicks;
        int64_t sec = ticks / sTicksPerSecond;
        int64_t rem = ticks % sTicksPerSecond;
        if (rem < 0) { rem += sTicksPerSecond; sec--; }
        struct timespec ts;
        ts.tv_sec = (time_t)sec;
        ts.tv_nsec = (long)(rem * 100);
        return ts;
    }
#endif

    // Current time, UTC.
    LLFileTime NowUtc();

    // Milliseconds since an arbitrary start (wraps after ~49 days, like GetTickCount).
    uint32_t TickMsec();
    // Pause this thread.
    void SleepMsec(uint32_t msec);

    // Unix seconds -> file time. Also stores the result in fileTime.
    inline LLFileTime FromUnix(time_t t, LLFileTime& fileTime)
    {
        // 64-bit multiply (Int32x32To64 truncated t to 32 bits, wrong after 2038).
        fileTime = FromTicks((int64_t)t * sTicksPerSecond + sUnixEpochTicks);
        return fileTime;
    }

    // <0, 0, >0 like strcmp (CompareFileTime). Unsigned, like CompareFileTime, so
    // sentinels such as {0, 0xFFFFFFFF} compare as the largest time.
    inline int Compare(const LLFileTime& ft1, const LLFileTime& ft2)
    {
        const uint64_t t1 = (uint64_t)ToTicks(ft1), t2 = (uint64_t)ToTicks(ft2);
        return (t1 < t2) ? -1 : (t1 > t2) ? 1 : 0;
    }

    // File time -> broken-down UTC time.
    bool ToSystemTime(const LLFileTime& utcFT, LLSysTime& utcST);
    // Broken-down UTC time -> file time.
    bool FromSystemTime(const LLSysTime& utcST, LLFileTime& utcFT);
    // File time -> broken-down local wall-clock time, using the UTC offset in effect
    // on that date (DST aware).
    bool ToLocalSystemTime(const LLFileTime& utcFT, LLSysTime& localST);
}
