//-----------------------------------------------------------------------------
// lldel - Delete (remove) files provided by DirectoryScan object
//
// Author: Dennis Lang - 2015
// http://landenlabs.com/
//
// This file is part of LLFile project.
//
// ----- License ----
//
// Copyright (c) 2026 Dennis Lang
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
// of the Software, and to permit persons to whom the Software is furnished to do
// so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
// FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
// COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
// IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
// CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
//-----------------------------------------------------------------------------

#include <iostream>
#include <assert.h>
#include "lldel.h"
#include "Security.h"


// ---------------------------------------------------------------------------

static const char sHelp[] =
" Delete " LLVERSION "\n"
"\n"
"  !0eSyntax:!0f\n"
"    [<switches>] <Pattern>...\n"
"\n"
"  !0eWhere switches are:!0f\n"
"   -A=[nrhs]           ; Limit files by attribute (n=normal r=readonly, h=hidden, s=system)\n"
"   -D                  ; Del directories only\n"
"   -D=<dirPat>[,...]   ; Only matching directories, see -P for path regEx\n"
"   -F                  ; Del files only\n"
"   -F=<filePat>,...    ; Limit to matching file patterns \n"
"   -f                  ; Force delete even if destination is set to read only\n"
"   -I=<infile>         ; Read filenames from infile or stdin if -\n"
"   -j                  ; Follow junctions (default: skip junctions)\n"
"   -n                  ; No delete, just echo command\n"
"   -o or -O            ; Over write file before deletion for security\n"
"   -p                  ; Prompt before delete\n"
"   -q                  ; Quiet, don't echo command (echo on by default)\n"
"   -r                  ; Recurse starting at from directory, matching file pattern\n"
"   -s                  ; show file size size\n"
"   -t[acm]             ; show Time a=access, c=creation, m=modified, n=none\n"
"   -u                  ; Enable undo, delete files and directories by moving to recycle bin\n"
"   -P=<srcPathPat>     ; RegEx regular expression pattern on source files full path\n"
"                           Ex delete all 'build' directories\n"
"                           lr  -P=\\\\build\\\\.*[.]png  -r . \n"
"   -Q=n                ; Quit after 'n' retries if error\n"
"   -T[acm]<op><value>  ; Test Time a=access, c=creation, m=modified\n"
"                       ; op=(Greater|Less|Equal)  Value= now|+/-hours|yyyy:mm:dd:hh:mm:ss \n"
"                       ; Value time parts significant from right to left, so mm:ss or hh:mm:ss, etc\n"
"                       ; Example   -TmcEnow    Show if modify or create time Equal to now\n"
"                       ; Example   -TmG-4.5   Show if modify time Greater than 4.5 hours ago\n"
"                       ; Example   -TaL04:00:00   Show if access time Less than 4am today\n"
"   -X=<pathPat>,...    ; Exclude patterns  -X=*.lib,*.obj,*.exe\n"
"                       ;  No space in patterns. Pattern applied against fullpath\n"
"                       ;  So *\\ma will exclude a directory ma or file ma \n"
"   -Z<op><value>       ; siZe op=(Greater|Less|Equal) value=num<units G|M|K>, ex -Zg100M \n"
"   -1=<output>         ; Redirect output to file \n"
"   -?                  ; Show this help\n"
"\n"
"  !0eWhere fromPattern is:!0f\n"
"    <file|Pattern> \n"
"    [<directory|pattern> \\]... <file|Pattern|#n> \n"
"\n"
"  Note - remember to end directory with \\ as in \n"
"       -rfq .\\foo-*\\   ; Recursively, forcefully quietly remove all files \n"
"                       ; and directories which start in a directory that \n"
"                       ; starts with foo- \n"

"\n"
"  Removing full directory (add trailing slash)\n"
"  If you use the -r for recursion, best to test with -n first to see what will get deleted \n"
"    lr -n -r dir1\\  dir_*2\\   \n"
"    lr    -r dir1\\  dir_*2\\   \n"
"    lr -rf dir*pat\\ file*pat  ; Directory pattern must end in slash else considered file pat\n"
"\n"
"  Notes these quotes are wrong, \\\" is passing trailing quote as part of file pattern \n"
"    lr -r \"dir-end-space \\\" \n"
"    lr -r \"dir-end-space \\\"file* \n"
"  Correct quotes, escape back slash \n"
"    lr -r \"dir-end-space \\\\\" \n"
"    lr -r \"dir-end-space \\\\\"file * \n"
"\n"
"  Remove empty directories \n"
"    lr  -n -D -r *   ;  -n to see what would occur without doing it\n"
"    lr     -D -r *   ;  Removing all directories will (fail on non-empty ones) \n"
"\n"
"  !0ePattern:!0f\n"
"      * = zero or more characters\n"
"      ? = any character\n"
"\n"
"\n";


LLDelConfig LLDel::sConfig;

// ---------------------------------------------------------------------------
LLDel::LLDel() :
    m_force(false),
    m_undo(false),      // true, delete moves file/folder into recycle bin.
    m_overWrite(false),
    m_errQuitCnt(0),
    m_errSleepSec(0),
    m_delFileCnt(0),
    m_delDirCnt(0),
    m_failFileCnt(0),
    m_failDirCnt(0)
{
    m_showAttr  =
        m_showCtime =
        m_showMtime =
        m_showAtime =
        m_showPath =
        m_showSize  =  false;

    m_totalSize = 0;

    sConfigp = &GetConfig();
}
        
// ---------------------------------------------------------------------------
LLConfig& LLDel::GetConfig()  
{
    return sConfig;
}

// ---------------------------------------------------------------------------
int LLDel::StaticRun(const char* cmdOpts, int argc, const char* pDirs[])
{
    LLDel LLDel;
    return LLDel.Run(cmdOpts, argc, pDirs);
}

// ---------------------------------------------------------------------------
int LLDel::Run(const char* cmdOpts, int argc, const char* pDirs[])
{
    std::string str;

    // Initialize stuff
    size_t nFiles = 0;
    m_dirScan.m_skipJunction = true;
    bool sortNeedAllData = m_showSize;

    if (argc == 0 && *cmdOpts == '\0')
        cmdOpts = "?";

    // Parse options
    while (*cmdOpts)
    {
        switch (*cmdOpts)
        {
        case 'f':
            m_force = true;
            break;
        case 'j':
            m_dirScan.m_skipJunction = false;
            break;

        case 's':   // Toggle showing size.
            sortNeedAllData |= m_showSize = !m_showSize;
            // m_dirSort.SetSortData(sortNeedAllData);
            break;
        case 't':   // Display Time selection
            {
                bool unknownOpt = false;
                while (cmdOpts[1] && !unknownOpt)
                {
                    cmdOpts++;
                    switch (ToLower(*cmdOpts))
                    {
                    case 'a':
                        sortNeedAllData = m_showAtime = true;
                        break;
                    case 'c':
                        sortNeedAllData = m_showCtime = true;
                        break;
                    case 'm':
                        sortNeedAllData = m_showMtime = true;
                        break;
                    case 'n':   // NoTime
                        sortNeedAllData  = false;
                        m_showAtime = m_showCtime = m_showMtime = false;
                        break;
                    default:
                        cmdOpts--;
                        unknownOpt = true;
                        break;
                    }
                }
                // m_dirSort.SetSortData(sortNeedAllData);
            }
            break;

        case 'o':
        case 'O':
            m_overWrite = true;
            break;

        case 'u':
            m_undo = true;
            break;
        case '?':
            Colorize(std::cout, sHelp);
            return sIgnore;
        default:
            if ( !ParseBaseCmds(cmdOpts))
                return sError;
        }

        // Advance to next parameter
        LLSup::AdvCmd(cmdOpts);
    }

    if (m_force && !LLSec::IsElevated())
    {
        // ErrorMsg() << "Warning - you don't have elevated (admin) privileges\n";
    }

    if (m_inFile.length() != 0)
    {
        LLSup::ReadFileList(m_inFile.c_str(), EntryCb, this);
    }

    // Iterate over dir patterns.
    for (int argn=0; argn < argc; argn++)
    {
        bool recurse = m_dirScan.m_recurse;
        m_dirScan.m_recurse &= !LLPath::IsFile(pDirs[argn]);
        m_dirScan.Init(pDirs[argn], NULL, m_dirScan.m_recurse);
        nFiles += m_dirScan.GetFilesInDirectory();
        m_dirScan.m_recurse = recurse;
    }

    if (m_echo || m_countError != 0)
    {
        LLMsg::Out() << "\n";
        SetColor(sConfig.m_colorHeader);

        if (m_countInReadOnly != 0)
            LLMsg::Out() << m_countInReadOnly << " ReadOnly Ignored (use -f to Force)\n";
        if (m_countError != 0)
            LLMsg::Out() << m_countError << " Errors\n";
        if (m_countIgnored != 0)
            LLMsg::Out() << m_countIgnored << " Ignored\n";

        LLMsg::Out() << ";Deleted ";
        if (m_countOutDir != 0)
            LLMsg::Out() << m_countOutDir << " Directories, ";
        LLMsg::Out() << m_countOutFiles << " Files, " << m_totalSize << " bytes\n";

        // DWORD m_seconds = LLTime::TickMsec() - m_startTick;
        // PresentMseconds(m_seconds);
        SetColor(sConfig.m_colorNormal);

        // TODO - decide if we use m_delFileCnt, m_delDirCnt, m_failFileCnt, m_failDirCnt
    }

	return ExitStatus((int)m_countOutFiles);
}

// https://devblogs.microsoft.com/oldnewthing/20120217-00/?p=8283


// #include <windows.h>
// #include <restartmanager.h>

// Rstrtmgr.lib


static int reportProcessOpenFile(const char* filePath) {
/* 
    DWORD sessionHandle = 0;

    // Create a Restart Manager session
    DWORD dwReason;

    if (RmStartSession(&sessionHandle, 0, NULL) != LLErrNone) {
        std::cerr << "Failed to start Restart Manager session." << std::endl;
        return 1;
    }

    // Register the file with the session
    PCWSTR pszFile = L"C:\\path\\to\\your\\file.txt";
    // pszFile = filePath.c_str();
    if (RmRegisterResources(sessionHandle, 1, &pszFile, 0, NULL, 0, NULL) != LLErrNone) {
        std::cerr << "Failed to register resource." << std::endl;
        RmEndSession(sessionHandle);
        return 1;
    }

    UINT nProcInfoNeeded = 0;
    RM_PROCESS_INFO rmUniqueProcess[10];
    UINT nProcesses = 10;

    // Get the processes that have the file open
    if (RmGetList(sessionHandle, &nProcInfoNeeded, &nProcesses, rmUniqueProcess, &dwReason) != LLErrNone) {
        std::cerr << "Failed to get process list." << std::endl;
        RmEndSession(sessionHandle);
        return 1;
    }

    // Print the process IDs
    for (UINT i = 0; i < nProcesses; i++) {
        std::cout << "Process id=" << rmUniqueProcess[i].Process.dwProcessId << " Name:" << rmUniqueProcess[i].strAppName << std::endl;
    }

    // Close the session
    RmEndSession(sessionHandle);
*/
    return 0;
}


// ---------------------------------------------------------------------------
int LLDel::ProcessEntry(
        const char* pDir,
        const LLFindData* pFileData,
        int depth)      // 0...n is directory depth, -n end-of nth diretory
{
    int retStatus = sIgnore;

    //  Filter on:
    //      m_onlyAttr      File or Directory, -F or -D
    //      m_onlyRhs       Attributes, -A=rhs
    //      m_includeDirList    Directories     -D=<dirPat>[,<dirPat>]....
    //      m_includeList       File patterns,  -F=<filePat>[,<filePat>]...
    //      m_grepSrcPathPat    Path pattern    -P=<pathPattern>
    //      m_onlySize          File size,      -Z op=(Greater|Less|Equal) value=num<units G|M|K>, ex -Zg100M
    //      m_excludeList   Exclude path patterns, -X=<pathPat>[,<pathPat>]...
    //      m_timeOp        Time, -T[acm]<op><value>  ; Test Time a=access, c=creation, m=modified\n
    //
    //  If pass, populate m_srcPath
    if ( !FilterDir(pDir, pFileData, depth))
        return sIgnore;

    if (m_isDir)
    {
        if (depth >= 0 && m_dirScan.m_recurse)
            return sIgnore;   // Ignore directories going in (depth > 0), wait until going out (depth < 0)

        LLPath::RemoveLastSlash(m_srcPath);

        // Never remove the current directory. A pattern like '-D -r *' makes the scan report its
        // starting directory '.' last; removing it fails (it's our own cwd) and used to fall into
        // the in-use path below, which schedules a delete-on-reboot when running elevated.
        char fullPath[MAX_PATH], cwd[MAX_PATH];
        if (LLFs::FullPath(m_srcPath, fullPath, std::size(fullPath)) != 0 &&
            LLFs::CurrentDir(cwd, std::size(cwd)) != 0)
        {
            auto trimSlash = [](char* p) { size_t n = strlen(p); if (n > 0 && LLPath::IsSlash(p[n-1])) p[n-1] = '\0'; };
            trimSlash(fullPath);
            trimSlash(cwd);
            if (LLStrICmp(fullPath, cwd) == 0)
                return sIgnore;
        }
    }

    if (m_force || LLPath::IsWriteable(pFileData->dwFileAttributes))
    {
        // Check for keyboard input.
        if (LLConsole::KeyHit())
        {
            char c = GetCh();
            switch (c)
            {
            case 'e':
                m_echo = !m_echo;
                break;
            case 'p':   // pause
                 std::cout << " paused ";
                 while ( !GetCh())
                 { }
            }
        }

        if (m_echo || m_prompt)
        {
            std::cout << (m_isDir ? "rmdir " : "delete ");

            if (m_showAttr)
            {
                // ShowAttributes(LLMsg::Out(), pDir, *pFileData, false);
                LLMsg::Out() << LLDel::sConfig.m_dirFieldSep;
            }
            if (m_showCtime)
                LLSup::Format(LLMsg::Out(), pFileData->ftCreationTime) << LLDel::sConfig.m_dirFieldSep ;
            if (m_showMtime)
                 LLSup::Format(LLMsg::Out(), pFileData->ftLastWriteTime) << LLDel::sConfig.m_dirFieldSep;
            if (m_showAtime)
                 LLSup::Format(LLMsg::Out(), pFileData->ftLastAccessTime) << LLDel::sConfig.m_dirFieldSep;
            if (m_showSize)
                LLMsg::Out() << std::setw(LLDel::sConfig.m_fzWidth) << m_fileSize << LLDel::sConfig.m_dirFieldSep;

            std::cout << m_srcPath << std::endl;

            if (m_prompt && m_exec && PromptAnsQuit())
            {
                LLMsg::Out() << s_ignoreActionMsg;
                return sIgnore;
            }
        }

        if (m_exec)
        {
            int rmErr = -1;

            if ( !LLPath::IsWriteable(pFileData->dwFileAttributes))
                LLFs::SetAttributes(m_srcPath, pFileData->dwFileAttributes & ~FILE_ATTRIBUTE_READONLY);

            if (m_isDir)
            {
                if (LLSup::RemoveDirectory(m_srcPath, m_undo) == -1)
                {
                    // ignore directory delete errors on entry attempt if recursing.
                    if (depth < 0 || m_dirScan.m_recurse == false)
                    {
                        rmErr = _doserrno;
                        LLErr werr = LLError::Last();

                        if (rmErr == EIO)
                        {
                            LLSec::TakeOwnership(m_srcPath);
                            rmErr = LLSup::RemoveDirectory(m_srcPath, m_undo);
                            rmErr = _doserrno;
                            werr = LLError::Last();
                        }
                        else if (werr == LLErrSharingViolation)
                        {
                            if (0 != LLFs::Move(m_srcPath, NULL, MOVEFILE_DELAY_UNTIL_REBOOT))
                            {
                                SetColor(LLDel::sConfig.m_colorError);
                                ErrorMsg() << "Object in use, Marked to delete on boot:" << m_srcPath << std::endl;
                                SetColor(LLDel::sConfig.m_colorNormal);
                                rmErr = 0;
                            }
                        }

                        if (rmErr != 0)
                        {
                            if (m_echo)
                            {
                                char errBuf[LL_MAX_PATH];
                                LLStrError(errBuf, sizeof(errBuf), errno);
                                SetColor(LLDel::sConfig.m_colorError);
                                ErrorMsg() << " rmdir " << " error " << errBuf << " on " << m_srcPath << std::endl;
                                SetColor(LLDel::sConfig.m_colorNormal);
                            }
                            m_countError++;
                            m_failDirCnt++;
                        }
                    }
                }
                else
                {
                    retStatus = sOkay;
                    m_countOutDir++;
                    m_delDirCnt++;
                }
            }
            else
            {
                if (m_overWrite)
                    LLSup::OverWriteFile(m_srcPath);    // Destroy file before deletion.

                if ((rmErr = LLSup::RemoveFile(m_srcPath, m_undo, m_overWrite)) != 0)
                {
                    rmErr = _doserrno;
                    LLErr werr = LLError::Last();

                    if (rmErr == ESRCH)
                    {
                        reportProcessOpenFile(m_srcPath);
                    }
                    else if (rmErr == EIO)
                    {
                        LLSec::TakeOwnership(m_srcPath);
                        rmErr = LLSup::RemoveFile(m_srcPath, m_undo, m_overWrite);
                    } 
                    else if (rmErr == 123) 
                    {
                        m_srcPath = LLPath::Join(pDir, pFileData->cAlternateFileName);
                        rmErr = LLSup::RemoveFile(m_srcPath, m_undo, m_overWrite);
                    }

                    if (rmErr != 0)
                    {
#ifdef HAVE_WIN
                        WCHAR wBuf[LL_MAX_PATH];
                        WCHAR* wPath = DirectoryScan::getFullName_W(pDir, strlen(pDir), pFileData, wBuf, std::size(wBuf));
#endif

                        if (m_echo)
                        {
                            std::string errmsg = LLMsg::GetErrorMsg(LLError::Last());

                            char errBuf[LL_MAX_PATH];
                            LLStrError(errBuf, sizeof(errBuf), _doserrno);
                            SetColor(LLDel::sConfig.m_colorError);
                            if (rmErr == ESRCH || rmErr == ENOENT) {
#ifdef HAVE_WIN
                                if (wPath != nullptr) {
                                    errno = 0;
                                    rmErr = _wremove(wPath);
                                    if (rmErr == -1)
                                        rmErr = errno;
                                }
#endif
                                if (rmErr != 0)
                                    ErrorMsg() << " Delete error - Folder protected or File open or in use: " << m_srcPath << std::endl;
                            } 
                            else
                                ErrorMsg() << " del error - " << errBuf << " " << errmsg << " on " << m_srcPath << std::endl;

                            SetColor(LLDel::sConfig.m_colorNormal);
                        }

                        for (DWORD tryCnt = m_errQuitCnt; rmErr == EACCES && tryCnt > 0; tryCnt--)
                        {
                            LLTime::SleepMsec(DWORD(m_errSleepSec * 1000));
                            rmErr = LLSup::RemoveFile(m_srcPath, m_undo, m_overWrite);
                        }

                        if (rmErr != 0) {
                            m_countError++;
                            m_failFileCnt++;
                        }
                    }
                }

                if (rmErr == 0)
                {
                    retStatus = sOkay;
                    m_countOutFiles++;
                    m_delFileCnt++;
                    m_totalSize += m_fileSize;
                }
            }
        }
    }
    else
    {
        if (m_echo)
        {
            SetColor(LLDel::sConfig.m_colorIgnored);
            LLMsg::Out() << " ReadOnly:" << m_srcPath << std::endl;
            SetColor(LLDel::sConfig.m_colorNormal);
        }
        m_countInReadOnly++;
    }

	return retStatus;	// sOkay = 1, means one file or directory was deleted.
}

