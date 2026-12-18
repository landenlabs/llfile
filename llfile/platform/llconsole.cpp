//-----------------------------------------------------------------------------
// llconsole - Console colors, size, cursor and key input (Phase 6 helper).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#include "llconsole.h"

#ifdef HAVE_WIN
#include <conio.h>
#include <fcntl.h>
#include <io.h>
#include <stdio.h>

static HANDLE StdHandle(LLConsole::Stream stream)
{
    switch (stream)
    {
    case LLConsole::eStdErr: return GetStdHandle(STD_ERROR_HANDLE);
    case LLConsole::eStdIn:  return GetStdHandle(STD_INPUT_HANDLE);
    default:                 return GetStdHandle(STD_OUTPUT_HANDLE);
    }
}
#endif

// ---------------------------------------------------------------------------
bool LLConsole::IsConsole(Stream stream)
{
#ifdef HAVE_WIN
    DWORD consoleMode;
    return GetConsoleMode(StdHandle(stream), &consoleMode) != 0;
#endif
}

// ---------------------------------------------------------------------------
bool LLConsole::GetColor(LLColor& attr, Stream stream)
{
#ifdef HAVE_WIN
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(StdHandle(stream), &info))
        return false;
    attr = info.wAttributes;
    return true;
#endif
}

// ---------------------------------------------------------------------------
void LLConsole::SetColor(LLColor attr, Stream stream)
{
#ifdef HAVE_WIN
    SetConsoleTextAttribute(StdHandle(stream), attr);
#endif
}

// ---------------------------------------------------------------------------
int LLConsole::Width()
{
#ifdef HAVE_WIN
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(StdHandle(eStdOut), &info))
        return 0;
    return info.dwMaximumWindowSize.X;
#endif
}

// ---------------------------------------------------------------------------
bool LLConsole::GetCursorX(int& x)
{
#ifdef HAVE_WIN
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(StdHandle(eStdOut), &info))
        return false;
    x = info.dwCursorPosition.X;
    return true;
#endif
}

// ---------------------------------------------------------------------------
void LLConsole::WriteInPlace(const char* msg, size_t len)
{
#ifdef HAVE_WIN
    HANDLE hOut = StdHandle(eStdOut);
    CONSOLE_SCREEN_BUFFER_INFO info;
    DWORD written;
    GetConsoleScreenBufferInfo(hOut, &info);
    WriteConsoleA(hOut, msg, (DWORD)len, &written, 0);
    SetConsoleCursorPosition(hOut, info.dwCursorPosition);
#endif
}

// ---------------------------------------------------------------------------
char LLConsole::GetChar()
{
#ifdef HAVE_WIN
    return (char)_getch();
#endif
}

// ---------------------------------------------------------------------------
char LLConsole::GetCharEcho()
{
#ifdef HAVE_WIN
    return (char)_getche();
#endif
}

// ---------------------------------------------------------------------------
bool LLConsole::KeyHit()
{
#ifdef HAVE_WIN
    return _kbhit() != 0;
#endif
}

// ---------------------------------------------------------------------------
void LLConsole::SetBinary(Stream stream)
{
#ifdef HAVE_WIN
    _setmode(_fileno(stream == eStdIn ? stdin : (stream == eStdErr ? stderr : stdout)), _O_BINARY);
#endif
}

// ---------------------------------------------------------------------------
void LLConsole::Beep(unsigned freqHz, unsigned durationMs)
{
#ifdef HAVE_WIN
    ::Beep(freqHz, durationMs);
#endif
}
