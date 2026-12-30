#pragma once
// Shared helpers for the unit tests.
#include "doctest.h"
#include "llplatform.h"
#include "platform/llfs.h"
#include "platform/lltime.h"
#include "platform/lldiriter.h"
#include "platform/llerror.h"
#include "ll_stdhdr.h"
#include <string>
#include <fstream>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>

// "a/b/c" with '/' replaced by the native separator, so one expectation works on every OS.
inline std::string NP(std::string path)
{
    for (char& c : path)
        if (c == '/')
            c = LL_DIR_CHR;
    return path;
}

// Fresh, empty temp directory for one test case; removed (best effort) at scope exit.
class TempDir
{
public:
    TempDir()
    {
        char buf[LL_MAX_PATH];
        std::string base = LLFs::CurrentDir();
        const char* tmp = getenv("TMPDIR");
        if (tmp == nullptr) tmp = getenv("TEMP");
        if (tmp != nullptr) base = tmp;
        if (!base.empty() && base.back() != LL_DIR_CHR && base.back() != '/')
            base += LL_DIR_CHR;
        static int sCount = 0;
        snprintf(buf, sizeof(buf), "%sllunit_%u_%d", base.c_str(), (unsigned)LLTime::TickMsec(), ++sCount);
        m_path = buf;
        LLFs::MakeDir(m_path.c_str());
    }
    ~TempDir() { RemoveTree(m_path); }

    const std::string& Path() const { return m_path; }
    std::string operator/(const std::string& name) const { return m_path + LL_DIR_CHR + NP(name); }

    // Write a file with the given content; returns its path.
    std::string Write(const std::string& name, const std::string& content) const
    {
        const std::string path = *this / name;
        std::ofstream out(path, std::ios::binary);
        out << content;
        return path;
    }

private:
    static void RemoveTree(const std::string& dir);
    std::string m_path;
};
