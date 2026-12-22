//-----------------------------------------------------------------------------
// llsecurity - Explain why a file or directory can not be deleted or altered.
//
// Windows: owner, ACL, integrity label, effective access (AccessCheck), open
//          tests, Restart Manager (who has the file open), pending reboot
//          operations, Windows Resource Protection, Controlled Folder Access
//          (Ransomware protection) and Smart App Control.
// POSIX:   owner/group, mode bits, access(), immutable/append flags and
//          lsof for who has the file open (Phase 7, not yet built/tested).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#pragma once

#include "../llplatform.h"
#include <iostream>
#include <string>
#include <vector>

// A process which has a file open.
struct LLOpenBy
{
    unsigned long   pid = 0;
    std::string     app;        // application / command name
    std::string     service;    // Windows service short name, if any
};

namespace LLFileSecurity
{
    // List processes which currently have path open (files only).
    // Windows uses Restart Manager, POSIX uses lsof. Empty if none or unknown.
    std::vector<LLOpenBy> OpenBy(const char* path);

    // Format LLOpenBy as "app (pid n)".
    std::string ToString(const LLOpenBy& openBy);

    // Write a tab indented report, ending with "Can delete:" and "Can modify:"
    // summary lines plus "Hint:" lines. Returns false if path does not exist.
    bool Report(std::ostream& out, const char* path);
}
