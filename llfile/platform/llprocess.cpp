//-----------------------------------------------------------------------------
// llprocess - Run a child process (Phase 6 helper).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#include "llprocess.h"
#include <string>

#ifndef HAVE_WIN
#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char** environ;

namespace {
uint32_t StatusToExitCode(int status)
{
    if (WIFEXITED(status))
        return (uint32_t)WEXITSTATUS(status);
    if (WIFSIGNALED(status))
        return 128u + (uint32_t)WTERMSIG(status);     // shell convention
    return (uint32_t)-1;
}
}
#endif

// ---------------------------------------------------------------------------
LLProcess::~LLProcess()
{
#ifdef HAVE_WIN
    if (m_process != NULL)
        CloseHandle(m_process);
    if (m_thread != NULL)
        CloseHandle(m_thread);
#else
    // Reap a finished child so it doesn't stay a zombie; a running one is left alone.
    if (m_pid > 0 && !m_exited)
        Wait(0);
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
#else
    // Run through the shell, like CreateProcess("cmd /c ...") callers expect.
    char shell[] = "/bin/sh";
    char dashC[] = "-c";
    std::string cmdLine(commandLine);
    char* argv[] = { shell, dashC, &cmdLine[0], nullptr };
    pid_t pid = 0;
    int err = posix_spawn(&pid, "/bin/sh", nullptr, nullptr, argv, environ);
    if (err != 0)
    {
        errno = err;
        return false;
    }
    m_pid = (int)pid;
    m_exited = false;
    m_exitCode = 0;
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
#else
    if (m_pid <= 0 || m_exited)
        return true;
    int status = 0;
    if (waitMsec < 0)
    {
        pid_t r;
        do {
            r = waitpid((pid_t)m_pid, &status, 0);
        } while (r < 0 && errno == EINTR);
        m_exited = true;
        m_exitCode = (r > 0) ? StatusToExitCode(status) : (uint32_t)-1;
        return true;
    }
    // Poll; there is no waitpid with a timeout.
    int waited = 0;
    for (;;)
    {
        pid_t r = waitpid((pid_t)m_pid, &status, WNOHANG);
        if (r > 0 || (r < 0 && errno != EINTR))
        {
            m_exited = true;
            m_exitCode = (r > 0) ? StatusToExitCode(status) : (uint32_t)-1;
            return true;
        }
        if (waited >= waitMsec)
            return false;
        struct timespec ts = { 0, 10 * 1000000L };
        nanosleep(&ts, nullptr);
        waited += 10;
    }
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
#else
    if (m_pid <= 0)
        return false;
    if (!m_exited)
    {
        int status = 0;
        if (waitpid((pid_t)m_pid, &status, WNOHANG) <= 0)
            return false;
        m_exited = true;
        m_exitCode = StatusToExitCode(status);
    }
    exitCode = m_exitCode;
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
#else
    if (m_pid > 0 && !m_exited)
    {
        kill((pid_t)m_pid, SIGKILL);
        if (Wait(1000))
            m_exitCode = exitCode;      // report the caller's code, like TerminateProcess
    }
#endif
}

// ---------------------------------------------------------------------------
bool LLProcess::IsStarted() const
{
#ifdef HAVE_WIN
    return m_process != NULL;
#else
    return m_pid > 0;
#endif
}
