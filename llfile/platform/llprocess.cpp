//-----------------------------------------------------------------------------
// llprocess - Run a child process (Phase 6 helper).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#include "llprocess.h"
#include <string>

// ---------------------------------------------------------------------------
LLProcess::~LLProcess()
{
#ifdef HAVE_WIN
    if (m_process != NULL)
        CloseHandle(m_process);
    if (m_thread != NULL)
        CloseHandle(m_thread);
#endif
}

// ---------------------------------------------------------------------------
bool LLProcess::Start(const char* commandLine)
{
#ifdef HAVE_WIN
    STARTUPINFO si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));

    std::string cmdLine(commandLine);   // CreateProcess may modify the buffer
    if (!CreateProcess(
        NULL,           // No module name (use command line)
        &cmdLine[0],    // Command line
        NULL,           // Process handle not inheritable
        NULL,           // Thread handle not inheritable
        FALSE,          // Set handle inheritance to FALSE
        0,              // No creation flags
        NULL,           // Use parent's environment block
        NULL,           // Use parent's starting directory
        &si,
        &pi))
    {
        return false;
    }
    m_process = pi.hProcess;
    m_thread = pi.hThread;
    return true;
#endif
}

// ---------------------------------------------------------------------------
bool LLProcess::Wait(int waitMsec)
{
#ifdef HAVE_WIN
    if (m_process == NULL)
        return true;
    return WaitForSingleObject(m_process, (waitMsec < 0) ? INFINITE : (DWORD)waitMsec) != WAIT_TIMEOUT;
#endif
}

// ---------------------------------------------------------------------------
bool LLProcess::ExitCode(uint32_t& exitCode) const
{
#ifdef HAVE_WIN
    DWORD code = 0;
    if (m_process == NULL || !GetExitCodeProcess(m_process, &code) || code == STILL_ACTIVE)
        return false;
    exitCode = code;
    return true;
#endif
}

// ---------------------------------------------------------------------------
void LLProcess::Kill(uint32_t exitCode)
{
#ifdef HAVE_WIN
    if (m_process != NULL)
    {
        TerminateProcess(m_process, exitCode);
        WaitForSingleObject(m_process, 1000);
    }
#endif
}

// ---------------------------------------------------------------------------
bool LLProcess::IsStarted() const
{
#ifdef HAVE_WIN
    return m_process != NULL;
#endif
}
