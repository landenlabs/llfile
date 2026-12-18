//-----------------------------------------------------------------------------
// llconsole - Console colors, size, cursor and key input (Phase 6 helper).
//
// LLColor keeps the Windows console attribute layout (FOREGROUND_* in bits 0-3,
// BACKGROUND_* in bits 4-7) on every platform; POSIX (Phase 7) maps it to ANSI escapes.
//
// Windows: wraps GetStdHandle / GetConsoleMode / GetConsoleScreenBufferInfo /
//          SetConsoleTextAttribute / WriteConsoleA / _getch / _kbhit / Beep 1:1.
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#pragma once

#include "../llplatform.h"
#include <stddef.h>

namespace LLConsole
{
    enum Stream { eStdOut, eStdErr, eStdIn };

    // True if the stream is an interactive console (not redirected to a file or pipe).
    bool IsConsole(Stream stream);

    // Current color attribute; returns false (attr unchanged) if not a console.
    bool GetColor(LLColor& attr, Stream stream = eStdOut);
    // Set color attribute; no-op if not a console.
    void SetColor(LLColor attr, Stream stream = eStdOut);

    // Maximum window width in characters, 0 if not a console.
    int Width();
    // Cursor column; returns false (x unchanged) if not a console.
    bool GetCursorX(int& x);

    // Write msg to the console and put the cursor back where it was (progress display).
    void WriteInPlace(const char* msg, size_t len);

    // Read one key from the console without waiting for Enter, without / with echo.
    char GetChar();
    char GetCharEcho();
    // True if a key press is waiting.
    bool KeyHit();

    void Beep(unsigned freqHz, unsigned durationMs);

    // Binary (untranslated) stdin/stdout: no CR LF <-> LF conversion. POSIX: no-op.
    void SetBinary(Stream stream);
}
