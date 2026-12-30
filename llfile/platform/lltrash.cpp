//-----------------------------------------------------------------------------
// lltrash - Move a file or directory to the trash / Recycle Bin (Phase 6 helper).
//
// This file is part of LLFile project.
//-----------------------------------------------------------------------------

#include "lltrash.h"
#include <string>

#ifdef HAVE_WIN
#include <shellapi.h>
#pragma comment(lib, "shell32")
#else
#include "llfs.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace {
bool IsEmptyDir(const char* path)
{
    DIR* dir = opendir(path);
    if (dir == nullptr)
        return false;
    int count = 0;
    while (struct dirent* pEnt = readdir(dir))
        if (strcmp(pEnt->d_name, ".") != 0 && strcmp(pEnt->d_name, "..") != 0)
            count++;
    closedir(dir);
    return count == 0;
}

bool Exists(const std::string& path)
{
    struct stat st;
    return lstat(path.c_str(), &st) == 0;
}

#ifndef __APPLE__
// Path= value of a freedesktop .trashinfo file (percent-encoded).
std::string UrlEncode(const std::string& path)
{
    std::string out;
    char hex[4];
    for (unsigned char c : path)
    {
        if (isalnum(c) || strchr("/-_.~", c) != nullptr)
            out += (char)c;
        else
        {
            snprintf(hex, sizeof(hex), "%%%02X", c);
            out += hex;
        }
    }
    return out;
}
#endif
}
#endif

// ---------------------------------------------------------------------------
int LLTrash::Move(const char* path, bool isDir)
{
#ifdef HAVE_WIN
    const size_t len = strlen(path);
    if (len + 2 >= 512)        // LL_MAX_PATH, the limit callers had
        return -1;      // Filename too long

    // pFrom is a list of NUL-terminated names ending with an extra NUL.
    std::string pathzz(path, len);
    pathzz.push_back('\0');

    SHFILEOPSTRUCT fileop;
    memset(&fileop, 0, sizeof(fileop));
    fileop.wFunc = FO_DELETE;
    fileop.fFlags = FOF_ALLOWUNDO | FOF_SILENT | FOF_NOCONFIRMATION | FOF_NOERRORUI
        | (isDir ? FOF_NORECURSION : FOF_FILESONLY);
    fileop.pFrom = pathzz.c_str();
    return SHFileOperation(&fileop);
#else
    // macOS: ~/.Trash.  Linux: freedesktop.org trash ($XDG_DATA_HOME/Trash, files + info).
    // Only the home volume's trash is used; other volumes return EXDEV.
    const std::string full = LLFs::FullPath(path);
    if (full.empty())
        return errno ? errno : ENOENT;
    if (full.size() + 2 >= 512)
        return -1;
    if (isDir && !IsEmptyDir(full.c_str()))
        return Exists(full) ? ENOTEMPTY : ENOENT;

    const char* home = getenv("HOME");
    if (home == nullptr || *home == '\0')
        return ENOENT;
#ifdef __APPLE__
    const std::string filesDir = std::string(home) + "/.Trash";
    mkdir(filesDir.c_str(), 0700);
#else
    const char* xdg = getenv("XDG_DATA_HOME");
    const std::string trashDir = (xdg != nullptr && *xdg != '\0')
        ? std::string(xdg) + "/Trash" : std::string(home) + "/.local/share/Trash";
    const std::string filesDir = trashDir + "/files";
    const std::string infoDir  = trashDir + "/info";
    mkdir((std::string(home) + "/.local").c_str(), 0700);
    mkdir((std::string(home) + "/.local/share").c_str(), 0700);
    mkdir(trashDir.c_str(), 0700);
    mkdir(filesDir.c_str(), 0700);
    mkdir(infoDir.c_str(), 0700);
#endif

    // Unique name in the trash: name, name.2, name.3, ...
    std::string name = full.substr(full.find_last_of('/') + 1);
    std::string base = name;
    for (int n = 2; Exists(filesDir + "/" + name)
#ifndef __APPLE__
            || Exists(infoDir + "/" + name + ".trashinfo")
#endif
            ; n++)
        name = base + "." + std::to_string(n);

#ifndef __APPLE__
    // Write the info file first, as the spec asks.
    const std::string infoPath = infoDir + "/" + name + ".trashinfo";
    FILE* info = fopen(infoPath.c_str(), "w");
    if (info == nullptr)
        return errno;
    char when[32];
    time_t now = time(nullptr);
    struct tm tm;
    localtime_r(&now, &tm);
    strftime(when, sizeof(when), "%Y-%m-%dT%H:%M:%S", &tm);
    fprintf(info, "[Trash Info]\nPath=%s\nDeletionDate=%s\n", UrlEncode(full).c_str(), when);
    fclose(info);
#endif

    if (rename(full.c_str(), (filesDir + "/" + name).c_str()) != 0)
    {
        const int err = errno;
#ifndef __APPLE__
        unlink(infoPath.c_str());
#endif
        return err;
    }
    return 0;
#endif
}
