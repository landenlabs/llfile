//-----------------------------------------------------------------------------
// llprocess - Run a child process (Phase 6 helper).
//
// Windows: wraps CreateProcess / WaitForSingleObject / GetExitCodeProcess /
//          TerminateProcess 1:1.
// POSIX (Phase 7): posix_spawn / waitpid (+ timeout loop) / kill.
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#pragma once

#include "../llplatform.h"
#include <stdint.h>

class LLProcess
{
public:
    LLProcess() = default;
    ~LLProcess();
    LLProcess(const LLProcess&) = delete;
    LLProcess& operator=(const LLProcess&) = delete;

    // Start commandLine (program and arguments in one string, platform quoting rules).
    // Output goes to our stdout/stderr. Returns false (see LLError::Last) if it can't start.
    bool Start(const char* commandLine);

    // Wait up to waitMsec (< 0 waits forever). Returns true if the process has exited.
    bool Wait(int waitMsec);

    // Exit code of an exited process; false if still running or unknown.
    bool ExitCode(uint32_t& exitCode) const;

    // Stop the process, with exitCode where the platform supports it.
    void Kill(uint32_t exitCode);

    bool IsStarted() const;

private:
#ifdef HAVE_WIN
    HANDLE m_process = NULL;
    HANDLE m_thread = NULL;
#else
    int              m_pid = 0;         // pid_t
    mutable bool     m_exited = false;  // set by ExitCode() too
    mutable uint32_t m_exitCode = 0;
#endif
};
