// Unit tests for llfile (doctest). Built from every llfile source except llfile.cpp (has main).
//   macOS/Linux: ./build.csh test        Windows: msbuild llfile-ms\llfile-tests.vcxproj
// Tests document CURRENT behavior. A test for a known bug states the correct behavior and is
// marked doctest::may_fail() with a comment, so a later fix flips it to passing.
#define DOCTEST_CONFIG_IMPLEMENT
#include "doctest.h"
#include "llmsg.h"
#include "test_util.h"
#ifdef _WIN32
#include <direct.h>     // _rmdir
#endif

void TempDir::RemoveTree(const std::string& dir)
{
    LLDirIter iter;
    LLFindData entry;
    const std::string pattern = dir + LL_DIR_CHR + "*";
    for (bool ok = iter.First(pattern.c_str(), entry); ok; ok = iter.Next(entry))
    {
        const std::string name = entry.cFileName;
        if (name == "." || name == "..")
            continue;
        const std::string path = dir + LL_DIR_CHR + name;
        if ((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0
            && (entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0)
            RemoveTree(path);
        else
        {
            LLFs::Chmod(path.c_str(), _S_IREAD | _S_IWRITE);
            LLFs::Delete(path.c_str());
        }
    }
    iter.Close();
    _rmdir(dir.c_str());
}

int main(int argc, char** argv)
{
    // Parse* helpers echo to LLMsg::Out() (std::cout); mute it, but keep the doctest report
    // on its own stream over the original stdout buffer.
    std::ostream report(std::cout.rdbuf());
    LLMsg::SetNullStream();
    doctest::Context context(argc, argv);
    context.setCout(&report);
    const int rc = context.run();
    LLMsg::RestoreStream();
    return rc;
}
