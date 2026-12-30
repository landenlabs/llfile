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
#else
#include <iostream>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

namespace {
int StdFd(LLConsole::Stream stream)
{
    switch (stream)
    {
    case LLConsole::eStdErr: return STDERR_FILENO;
    case LLConsole::eStdIn:  return STDIN_FILENO;
    default:                 return STDOUT_FILENO;
    }
}

// Terminals can't report their color, so remember the last one set.
// Default: white (grey) text on the default background.
LLColor sColor[2] = { 0x07, 0x07 };

// Windows color bits are B=1 G=2 R=4, ANSI color numbers are R=1 G=2 B=4.
int AnsiColor(unsigned rgb)
{
    return ((rgb & 4) ? 1 : 0) | ((rgb & 2) ? 2 : 0) | ((rgb & 1) ? 4 : 0);
}

// Read one byte from the terminal without line buffering.
char RawGetChar(bool echo)
{
    struct termios oldTio, rawTio;
    const bool isTty = tcgetattr(STDIN_FILENO, &oldTio) == 0;
    if (isTty)
    {
        rawTio = oldTio;
        rawTio.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
        rawTio.c_cc[VMIN] = 1;
        rawTio.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &rawTio);
    }
    char c = 0;
    if (read(STDIN_FILENO, &c, 1) != 1)
        c = 0;
    if (isTty)
        tcsetattr(STDIN_FILENO, TCSANOW, &oldTio);
    if (echo && c != 0)
    {
        std::cout << c;
        std::cout.flush();
    }
    return c;
}
}
#endif

// ---------------------------------------------------------------------------
bool LLConsole::IsConsole(Stream stream)
{
#ifdef HAVE_WIN
    DWORD consoleMode;
    return GetConsoleMode(StdHandle(stream), &consoleMode) != 0;
#else
    return isatty(StdFd(stream)) != 0;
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
#else
    if (!IsConsole(stream))
        return false;
    attr = sColor[stream == eStdErr ? 1 : 0];
    return true;
#endif
}

// ---------------------------------------------------------------------------
void LLConsole::SetColor(LLColor attr, Stream stream)
{
#ifdef HAVE_WIN
    SetConsoleTextAttribute(StdHandle(stream), attr);
#else
    // ANSI escape codes; nothing is written when the stream is redirected, so files
    // and pipes get plain text, as on Windows.
    if (stream == eStdIn || !IsConsole(stream))
        return;
    sColor[stream == eStdErr ? 1 : 0] = attr;
    const unsigned fg = attr & 0x0F;
    const unsigned bg = (attr >> 4) & 0x0F;
    std::string esc = "\033[0";
    if (fg != 0x07)                     // grey text = terminal default
        esc += ";" + std::to_string(((fg & 8) ? 90 : 30) + AnsiColor(fg));
    if (bg != 0)                        // black background = terminal default
        esc += ";" + std::to_string(((bg & 8) ? 100 : 40) + AnsiColor(bg));
    esc += "m";
    std::ostream& out = (stream == eStdErr) ? std::cerr : std::cout;
    out << esc;
    out.flush();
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
#else
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) != 0 || ws.ws_col == 0)
        return 0;
    return ws.ws_col;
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
#else
    return false;       // would need a terminal query; callers treat as "not a console"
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
#else
    if (!IsConsole(eStdOut))
        return;
    std::cout << "\0337";              // save cursor
    std::cout.write(msg, (std::streamsize)len);
    std::cout << "\0338";              // restore cursor
    std::cout.flush();
#endif
}

// ---------------------------------------------------------------------------
char LLConsole::GetChar()
{
#ifdef HAVE_WIN
    return (char)_getch();
#else
    return RawGetChar(false);
#endif
}

// ---------------------------------------------------------------------------
char LLConsole::GetCharEcho()
{
#ifdef HAVE_WIN
    return (char)_getche();
#else
    return RawGetChar(true);
#endif
}

// ---------------------------------------------------------------------------
bool LLConsole::KeyHit()
{
#ifdef HAVE_WIN
    return _kbhit() != 0;
#else
    struct termios oldTio, rawTio;
    if (tcgetattr(STDIN_FILENO, &oldTio) != 0)
        return false;
    rawTio = oldTio;
    rawTio.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &rawTio);
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    struct timeval tv = { 0, 0 };
    const bool hit = select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv) > 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &oldTio);
    return hit;
#endif
}

// ---------------------------------------------------------------------------
void LLConsole::SetBinary(Stream stream)
{
#ifdef HAVE_WIN
    _setmode(_fileno(stream == eStdIn ? stdin : (stream == eStdErr ? stderr : stdout)), _O_BINARY);
#else
    (void)stream;       // POSIX streams are always binary
#endif
}

// ---------------------------------------------------------------------------
void LLConsole::Beep(unsigned freqHz, unsigned durationMs)
{
#ifdef HAVE_WIN
    ::Beep(freqHz, durationMs);
#else
    (void)freqHz;
    (void)durationMs;
    if (IsConsole(eStdErr))
    {
        std::cerr << '\a';
        std::cerr.flush();
    }
#endif
}
