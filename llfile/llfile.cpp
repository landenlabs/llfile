//-----------------------------------------------------------------------------
// llfile - File/Directory scan engine
// Author:  DLang   2008
// http://landenlabs.com/
//
// This program started as a simple directory wildcard experiment.
// It has grown to slowly replace several of the DOS commands, such as:
//
//      dir
//      copy
//      move
//      del
//      unix find -exec <commdn>
//
//  The program continues to be an experiment, so no guaranties on
//  reliability and completeness.
//
//  Since the program can have several identities, there are two ways to
//  select which command mode to run in.
//
//      1. Command switch -x[c|d|r|e|f|w|p|o|i]
// 
//              c = copy
//              d = dir
//              e = execute
//              f = find
//              g = grep    ; Find or Find and Replace
//              i = install ; setup hardlinks between llfile.exe and its aliases
//              m = move
//              o = compare
//              p = printf
//              q = query (info) about file
//              r = remove (delete)
//              s = storage devices
//              u = uninstall   
//              w = where
//
//         Example:
//          llfile -xr  *.foo   ; remove files matching pattern *.foo
//          llfile -xd  *.foo   ; list directory of files matching *.foo
//
//      2. Rename or link the executable to command executable names.
//         Also Google fsutil to learn how to setup hardlinks, or run llcopy-install.bat
//
//              copy llfile.exe lldir.exe
//              copy llfile.exe llcopy.exe
//              copy llfile.exe llexec.exe
//              copy llfile.exe lldel.exe
//
//         When you use the specific executables, there name automatically
//         sets the default run mode.
//
//              lldir *.foo         ; runs directory command
//              lldel *.foo         ; runs delete command
//
//
//  The wildcard engine only support ? and *, but allows the wildcard
//  characters to appear multiple times, in the both the filename and directories.
//
//  The copy command also supports substitution of directories and name parts in
//  the destination file path.
//
//  Visit the source code for each command for specific help on that command or
//  run with the -? switch.
//
//      llfile -?       ; default help
//      llfile -xr -?   ; remove(delete) commands help
//      lldel -?        ; assuming lldel is a copy of llfile, show delete commands help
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



#include <stdio.h>
#include <ctype.h>
#include <fstream>
#include <iostream>
#include <iomanip>

#include "ll_stdhdr.h"
#include "dirscan.h"
#include "llbase.h"
#include "llcmp.h"
#include "llcopy.h"
#include "lldir.h"
#include "lldel.h"
#include "llexec.h"
#include "llmove.h"
#include "llfind.h"
#include "llinfo.h"
#include "llprintf.h"
#include "llreplace.h"
#include "llsize.h"

#include <vector>
#ifdef _WIN32
#include <crtdbg.h>   // memory/heap debugger
#endif
// _setmode
#ifdef _WIN32
#include <io.h>
#endif
#include <fcntl.h>

using namespace std;
// ---------------------------------------------------------------------------

static const char sHelp[] =
"LLFile " LLVERSION "\n"
"\n"
"  !0eDescription:!0f\n"
"    LLFile is a collection of directory and file processing commands using a flexible pattern matching engine.\n"
"\n"
"  !0eWeb Site:!0f\n"
"    http://landenlabs.com/  \n"
"\n"
"  !0eCommands:!0f\n"
"    Normally use use the -xi option to install the mapping to individual command short-cuts\n"
"      LLFile !02-xi!0f  \n"
"    or use llfile -x<c> to use a command directly, for example:\n"
"      LLFile !02-xg!0f !02-G=!0fHello *.txt \n"
"\n"
"  !0eShort-cut file commands:!0f\n"
"    ld   or lldir      ; List Directory info \n"
"    cmp  or llcmp      ; Compare files or directories \n"
"    lc   or llcopy     ; Copy files \n"
"    lr   or lldel      ; Remove files \n"
"    lm   or llmove     ; Move (rename) files \n"
"    lf   or llfind     ; Find files \n"
"    lg   or llgrep     ; Grep find and replace \n"
"    le   or llexec     ; Execute command on files \n"
"    p    or printf     ; Print file names \n"
"    x    or llquery    ; Query (info) about executables \n"
"    s    or llsize     ; List device size \n"
"\n"   
"  !0eExample:!0f\n"
"    ld                 ; List Directory information \n"
"    cmp file1 file2    ; Compare two files \n"
"    lc *.txt *1.bak    ; Copy files \n"
"\n"
"  !0eCommand syntax (normally just use -xi and then use short-cut commands):!0f\n";


// Possible commands (not all are implemented)
enum Cmd { eNone, eCmp, eCopy, eDir, eDel, eExec, eFind, eMove, eWhere, ePrintf, eGrep, eSize, eQuery, eInstall, eUninstall };
const char* CmdName[] = { 
    "None", "Compare", "Copy", "Dir", "Delete", "Execute", "Find", "Move", "Where",
    "Printf", "Grep", "Size", "Query", "Install", "Uninstall" };

//  Association between names and commands.
struct CmdAlias
{
    const char* name;
    Cmd  cmd;
};

static CmdAlias sCmdAlias[] =
{
    {"llcmp",   eCmp},
    {"cmp",     eCmp},
    {"o",       eCmp},
    {"llcopy",  eCopy},
    {"lc",      eCopy},
    {"c",       eCopy},
    {"lldel",   eDel},
    {"lr",      eDel},    
    {"r",       eDel},
    {"lldir",   eDir},
    {"ld",      eDir},
    {"d",       eDir},
    {"llexec",  eExec},
    {"le",      eExec},
    {"e",       eExec},
    {"llmove",  eMove},
    {"lm",      eMove},
    {"m",       eMove},
    {"llfind",  eFind},
    {"lf",      eFind},
    {"f",       eFind},
    {"where",   eWhere},
    {"w",       eWhere},
    {"p",       ePrintf},
    {"printf",  ePrintf},
#ifndef HAVE_WIN
    {"llwhere", eWhere},        // Unix installs only ll* names (see InstallName)
    {"llprintf", ePrintf},
#endif
    {"llgrep",  eGrep},
 //   {"llreplace",eGrep},
    {"lg",      eGrep},
 //   {"grep",    eGrep},
    {"g",       eGrep},
    {"lx", eQuery},
    {"x", eQuery},
#ifndef HAVE_WIN
    {"llinfo",  eQuery},
#endif
    {"s", eSize},
    {"llsize", eSize},
    {"llinstall",eInstall},
    {"i",       eInstall},
	{"llunstall",eUninstall},
    {"u",       eUninstall},
    {nullptr,      eNone},
};

// ---------------------------------------------------------------------------
// File name install/uninstall uses for an alias, empty to skip it.
// Windows: <alias>.exe for every alias. Unix: only the ll* names, since short
// names such as ld, cmp, w, printf and grep are standard Unix commands.
static std::string InstallName(const char* alias)
{
#ifdef HAVE_WIN
    return std::string(alias) + ".exe";
#else
    return (strncmp(alias, "ll", 2) == 0) ? std::string(alias) : std::string();
#endif
}

// ---------------------------------------------------------------------------
// Use program name to find default command mode, see table above.

Cmd GetDefaultCommand(const char* argv0)
{
    Cmd cmd = eNone;

    // Isolate program name.  c:/dir/dir/Prognm.exe  =>  prognm.exe
    char prognm[LL_MAX_PATH];
    LLStrCopy(prognm, std::size(prognm), argv0);

    int nmLen = (int)strlen(prognm);
    while (nmLen > 0 && strchr("\\/", prognm[nmLen-1]) == nullptr)
    {
        nmLen--;
        prognm[nmLen] = ToLower(prognm[nmLen]);
    }

    char* pPrognm = prognm + nmLen;

    for (int i=0; sCmdAlias[i].name != nullptr; i++)
    {
        if (LLStrNICmp(pPrognm, sCmdAlias[i].name, strlen(sCmdAlias[i].name)) == 0)
        {
            cmd = sCmdAlias[i].cmd;
            break;
        }
    }

    // std::cout << "Program:" << pPrognm << " command:" << CmdName[cmd] << std::endl;
    return cmd;
}

// ---------------------------------------------------------------------------
int main(int argc, const char* argv[])
{
    std::ios_base::sync_with_stdio(false);

    int exitStatus = -1;
    Cmd cmd = GetDefaultCommand(argv[0]);

    const int sMaxCmdOpts = 512;
    char cmdOpts[sMaxCmdOpts] = {0};
    char* pCmdOpts = cmdOpts;
    const char* pCmdEnd  = pCmdOpts + sMaxCmdOpts- 1;
    ClearMemory(cmdOpts, sizeof(cmdOpts));

#if defined(_DEBUG) && defined(HAVE_WIN)
        // Enable Microsoft built-in memory debugger
        _CrtSetReportMode( _CRT_WARN, _CRTDBG_MODE_FILE );
        _CrtSetReportFile( _CRT_WARN, _CRTDBG_FILE_STDOUT );
        _CrtSetReportMode( _CRT_ERROR, _CRTDBG_MODE_FILE );
        _CrtSetReportFile( _CRT_ERROR, _CRTDBG_FILE_STDOUT );
        _CrtSetReportMode( _CRT_ASSERT, _CRTDBG_MODE_FILE );
        _CrtSetReportFile( _CRT_ASSERT, _CRTDBG_FILE_STDOUT );

        // Enable memory leak on exit
        _CrtSetDbgFlag(_CRTDBG_LEAK_CHECK_DF | _CrtSetDbgFlag(_CRTDBG_REPORT_FLAG));

        // All 'CrtCheckMemory()' after every malloc/free
        _CrtSetDbgFlag( _CRTDBG_CHECK_ALWAYS_DF | _CrtSetDbgFlag(_CRTDBG_REPORT_FLAG));
        _CrtCheckMemory( );

        // Set the console mode to Unicode (UTF-16) to allow wcout to work correctly.
        // Does not work in this app, use of fput causes assertion error: ((_textmode_safe(fn) == __crt_lowio_text_mode::ansi)
        // _setmode(_fileno(stdout), _O_U16TEXT);
#endif

    try
    {
        int argn;
        for (argn = 1; argn < argc; argn++)
        {
            if (*argv[argn] == '-' || *argv[argn] == '+')
            {
                const char* argvPtr;
                for (argvPtr = argv[argn]+1; *argvPtr && pCmdOpts < pCmdEnd; argvPtr++)
                {
                    switch (*argvPtr)
                    {
                    case '?':
                        if (cmd == eNone)
                        {
                            // TODO - Show sHelp for llfile before command list.
                            Colorize(std::cout, sHelp);
                            Colorize(std::cout, "    LLFile !02-x<c>!0f\n\n  !0eWhere commands can be:!0f\n");
                            for (int i=0; sCmdAlias[i].name != nullptr; i++)
                                if (sCmdAlias[i].name[1] == '\0')
                                    std::cout << "     " << GreenFg << "-x" << sCmdAlias[i].name
                                        << "      "
                                        << WhiteFg << "; " << CmdName[sCmdAlias[i].cmd]
                                        << "\n";
                            return 0;
                        }
                        *pCmdOpts++ = *argvPtr;
                        break;

                    case 'x':   // -x<c>
                        if (argn == 1 && argvPtr[-1] == '-' && argvPtr[1] != '\0' && argvPtr == argv[argn]+1)
                        {
                            argvPtr++;
                            char abbreviatedCmd[2];
                            abbreviatedCmd[0] = *argvPtr;
                            abbreviatedCmd[1] = '\0';
                            cmd = GetDefaultCommand(abbreviatedCmd);
                            if (cmd == eNone) {
                                std::cerr << "Unknown -x option: " << argvPtr << std::endl;
                                return -1;
                            }
                            break;
                        }

                    default:
                        *pCmdOpts++ = *argvPtr;
                        break;
                    }
                }

                // Divide commands with end-of-command character so individual commands
                // can detect end of one option group and another
                if (pCmdOpts < pCmdEnd)
                    *pCmdOpts++ = sEOCchr;
                else
                    cerr << "Too many options, only processing:" << cmdOpts << std::endl;
            }
            else
            {
                break;
            }
        }

        int passArgc = argc - argn;
        const char** passArgv  = (passArgc == 0) ? nullptr : argv + argn;

        switch (cmd)
        {
        case eCmp:
            exitStatus = LLCmp::StaticRun(cmdOpts, passArgc, passArgv);
            break;
        case eCopy:
            exitStatus = LLCopy::StaticRun(cmdOpts, passArgc, passArgv);
            break;
        case eDel:
            exitStatus = LLDel::StaticRun(cmdOpts, passArgc, passArgv);
            break;
        case eNone: // Default to Directory listing
        case eDir:
            exitStatus = LLDir::StaticRun(cmdOpts, passArgc, passArgv);\
            break;
        case eExec:
            exitStatus = LLExec::StaticRun(cmdOpts, passArgc, passArgv);
            break;
        case eFind:
            exitStatus = LLFind::StaticRun(cmdOpts, passArgc, passArgv);
            break;
        case eMove:
            exitStatus = LLMove::StaticRun(cmdOpts, passArgc, passArgv);
            break;
        case eWhere:
            LLStrCat(cmdOpts, std::size(cmdOpts), "p" sEOCstr);
            exitStatus = LLFind::StaticRun(cmdOpts, passArgc, passArgv);
            break;
        case ePrintf:
            exitStatus = LLPrintf::StaticRun(cmdOpts, passArgc, passArgv);
            break;
        case eGrep:
            exitStatus = LLReplace::StaticRun(cmdOpts, passArgc, passArgv);
            break;
        case eSize:
            exitStatus = LLSize::StaticRun(cmdOpts, passArgc, passArgv);
            break;
        case eQuery:
            exitStatus = LLInfo::StaticRun(cmdOpts, passArgc, passArgv);
            break;
        case eInstall:
            {
                // Drive + directory of the exe (_splitpath dropped the drive).
                LLFs::SetCurrentDir(LLPath::GetDirectory(argv[0]).c_str());

                // std::string: argv[0] is a full path and overflowed the old char[120].
                const char* installArgs[2];
                std::string srcFile = argv[0];
                std::string dstAlias;
#ifdef HAVE_WIN
                if (strchr(srcFile.c_str(), '.') == nullptr)
                    srcFile += ".exe";
#endif

                installArgs[0] = srcFile.c_str();
                exitStatus = 0;

                for (CmdAlias* pCmdAlias = sCmdAlias;
                    pCmdAlias->cmd != eInstall &&
                    pCmdAlias->cmd != eNone;
                    pCmdAlias++)
                {
                    dstAlias = InstallName(pCmdAlias->name);
                    if (dstAlias.empty())
                        continue;
                    installArgs[1] = dstAlias.c_str();
                    // Hardlink llfile.exe to <alias>.exe

                    LLMsg::Out() << "llfile -xm -fOL " <<  installArgs[0] << " " <<  installArgs[1] << std::endl;
                    const char sLinkForceOveride[] = "L" sEOCstr "f"  sEOCstr  "O" sEOCstr;
                    exitStatus |= LLMove::StaticRun(sLinkForceOveride, 2, installArgs);
                }
                break;
            }
		case eUninstall:
            {
                // Drive + directory of the exe (_splitpath dropped the drive).
                const std::string dir = (passArgc == 1) ? std::string(passArgv[0]) : LLPath::GetDirectory(argv[0]);
                LLFs::SetCurrentDir(dir.c_str());

                // std::string: argv[0] is a full path and overflowed the old char[120].
                const char* installArgs[2];
                std::string srcFile = argv[0];
                std::string dstAlias;
#ifdef HAVE_WIN
                if (strchr(srcFile.c_str(), '.') == nullptr)
                    srcFile += ".exe";
#endif

                exitStatus = 0;

                std::cerr << "Redirect output into a batch file and run to uninstall LLFile suite\n";

                for (CmdAlias* pCmdAlias = sCmdAlias;
                    pCmdAlias->cmd != eInstall &&
                    pCmdAlias->cmd != eNone;
                    pCmdAlias++)
                {
                    dstAlias = InstallName(pCmdAlias->name);
                    if (dstAlias.empty())
                        continue;
                    installArgs[0] = dstAlias.c_str();
                    // Hardlink llfile.exe to <alias>.exe

                    // LLMsg::Out() << "llfile -xr -f " << installArgs[0] << std::endl;
                    const char sDelOptions[] = "f" sEOCstr;
                    exitStatus |= LLDel::StaticRun(sDelOptions, 1, installArgs);

                    // Can't break links while app is running, instead output commands to be run in batch file.
#ifdef HAVE_WIN
                    LLMsg::Out() << "del " << installArgs[0] << std::endl;
#else
                    LLMsg::Out() << "rm " << installArgs[0] << std::endl;
#endif
                }
                break;
            }
        default:
            break;
        }
    }
    catch (exception e)
    {
        ErrorMsg() << "Program threw exception "
            << e.what() << std::endl;
    }
    catch (...)
    {
        ErrorMsg() << "Program threw exception "
            << ", last error code=" << LLError::Last()
            << std::endl;
    }

#if defined(_DEBUG) && defined(HAVE_WIN)
    _CrtCheckMemory();
#endif

    return exitStatus;
}
