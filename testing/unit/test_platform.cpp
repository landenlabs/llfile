// File helpers against a temp directory: LLFs, LLFile, LLDirIter, DirectoryScan ids,
// MemMapFile, LLSup::CreateDirectories / RemoveFile / SetFileModTime / GetFileInfo.
#include "test_util.h"
#include "llsupport.h"
#include "llpath.h"
#include "dirscan.h"
#include "MemMapFile.h"
#include <algorithm>
#include <set>
#include <cstring>

static std::set<std::string> ListDir(const std::string& dir, const char* pat = "*")
{
    std::set<std::string> names;
    LLDirIter iter;
    LLFindData entry;
    const std::string pattern = dir + LL_DIR_CHR + pat;
    for (bool ok = iter.First(pattern.c_str(), entry); ok; ok = iter.Next(entry))
    {
        const std::string name = entry.cFileName;
        if (name != "." && name != "..")
            names.insert(name);
    }
    return names;
}

TEST_SUITE("LLFs")
{
    TEST_CASE("attributes of files, directories and missing paths")
    {
        TempDir tmp;
        const std::string file = tmp.Write("a.txt", "hello");
        CHECK(LLPath::IsFile(file.c_str()));
        CHECK_FALSE(LLPath::IsDirectory(file.c_str()));
        CHECK(LLPath::IsDirectory(tmp.Path().c_str()));
        CHECK(LLPath::PathExists(file.c_str()));
        CHECK_FALSE(LLPath::PathExists((tmp / "missing").c_str()));
        CHECK(LLFs::GetAttributes((tmp / "missing").c_str()) == INVALID_FILE_ATTRIBUTES);
        CHECK(LLError::Last() == LLErrFileNotFound);
    }

    TEST_CASE("Chmod read-only sets FILE_ATTRIBUTE_READONLY and back")
    {
        TempDir tmp;
        const std::string file = tmp.Write("ro.txt", "x");
        REQUIRE(LLFs::Chmod(file.c_str(), _S_IREAD) == 0);
        CHECK((LLFs::GetAttributes(file.c_str()) & FILE_ATTRIBUTE_READONLY) != 0);
        REQUIRE(LLFs::Chmod(file.c_str(), _S_IREAD | _S_IWRITE) == 0);
        CHECK((LLFs::GetAttributes(file.c_str()) & FILE_ATTRIBUTE_READONLY) == 0);
    }

    TEST_CASE("MakeDir, Move, Delete")
    {
        TempDir tmp;
        const std::string dir = tmp / "sub";
        CHECK(LLFs::MakeDir(dir.c_str()));
        CHECK_FALSE(LLFs::MakeDir(dir.c_str()));
        CHECK(LLError::Last() == LLErrAlreadyExists);

        const std::string a = tmp.Write("a.txt", "A");
        const std::string b = tmp.Write("b.txt", "B");
        CHECK_FALSE(LLFs::Move(a.c_str(), b.c_str(), 0));               // dst exists
        CHECK(LLFs::Move(a.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING));
        CHECK_FALSE(LLPath::PathExists(a.c_str()));

        LLFileInfo info;
        REQUIRE(LLFs::GetFileInfo(b.c_str(), info));
        CHECK(info.nFileSizeLow == 1);

        CHECK(LLFs::Delete(b.c_str()));
        CHECK_FALSE(LLFs::Delete(b.c_str()));
    }

    TEST_CASE("Copy copies data and refuses to overwrite with failIfExists")
    {
        TempDir tmp;
        const std::string src = tmp.Write("src.bin", std::string(100000, 'z'));
        const std::string dst = tmp / "dst.bin";
        REQUIRE(LLFs::Copy(src.c_str(), dst.c_str(), nullptr, nullptr, nullptr, LLCopyFailIfExists));
        LLFileInfo info;
        REQUIRE(LLFs::GetFileInfo(dst.c_str(), info));
        CHECK(info.nFileSizeLow == 100000);
        CHECK_FALSE(LLFs::Copy(src.c_str(), dst.c_str(), nullptr, nullptr, nullptr, LLCopyFailIfExists));
    }

    TEST_CASE("FullPath and CurrentDir")
    {
        TempDir tmp;
        const std::string old = LLFs::CurrentDir();
        REQUIRE(LLFs::SetCurrentDir(tmp.Path().c_str()));
        const std::string here = LLFs::CurrentDir();
        CHECK(LLFs::FullPath("x.txt") == here + LL_DIR_CHR + "x.txt");
        CHECK(LLFs::FullPath(NP("a/../b").c_str()) == here + LL_DIR_CHR + "b");
        REQUIRE(LLFs::SetCurrentDir(old.c_str()));
    }

    TEST_CASE("TempFileName creates a unique empty file")
    {
        TempDir tmp;
        char buf1[LL_MAX_PATH], buf2[LL_MAX_PATH];
        const std::string dir = tmp.Path() + LL_DIR_CHR;
        REQUIRE(LLFs::TempFileName(dir.c_str(), buf1, sizeof(buf1)));
        REQUIRE(LLFs::TempFileName(dir.c_str(), buf2, sizeof(buf2)));
        CHECK(std::string(buf1) != std::string(buf2));
        CHECK(LLPath::IsFile(buf1));
        CHECK(std::string(buf1).rfind(dir, 0) == 0);
    }
}

TEST_SUITE("LLFile")
{
    TEST_CASE("write, append, read, seek, size")
    {
        TempDir tmp;
        const std::string path = tmp / "f.bin";
        size_t n = 0;
        {
            LLFile f;
            REQUIRE(f.Open(path.c_str(), LLFile::eWriteCreate));
            REQUIRE(f.Write("hello", 5, n));
            CHECK(n == 5);
        }
        {
            LLFile f;
            REQUIRE(f.Open(path.c_str(), LLFile::eAppend));
            REQUIRE(f.Write(" world", 6, n));
        }
        LLFile f;
        REQUIRE(f.Open(path.c_str(), LLFile::eRead));
        int64_t size = 0;
        REQUIRE(f.Size(size));
        CHECK(size == 11);
        char buf[32] = {};
        REQUIRE(f.Seek(6));
        REQUIRE(f.Read(buf, sizeof(buf), n));
        CHECK(n == 5);
        CHECK(std::string(buf, n) == "world");
        REQUIRE(f.Read(buf, sizeof(buf), n));
        CHECK(n == 0);                                  // end of file is success with 0 bytes
    }

    TEST_CASE("eWriteCreate does not truncate an existing file")
    {
        TempDir tmp;
        const std::string path = tmp.Write("f.txt", "1234567890");
        LLFile f;
        REQUIRE(f.Open(path.c_str(), LLFile::eWriteCreate));
        size_t n = 0;
        REQUIRE(f.Write("ab", 2, n));
        f.Close();
        LLFileInfo info;
        REQUIRE(LLFs::GetFileInfo(path.c_str(), info));
        CHECK(info.nFileSizeLow == 10);
    }

    TEST_CASE("eRead and eWriteExisting fail on a missing file")
    {
        TempDir tmp;
        LLFile f;
        CHECK_FALSE(f.Open((tmp / "none").c_str(), LLFile::eRead));
        CHECK_FALSE(f.IsOpen());
        CHECK_FALSE(f.Open((tmp / "none").c_str(), LLFile::eWriteExisting));
    }
}

TEST_SUITE("LLDirIter")
{
    TEST_CASE("lists files and directories, filters by pattern")
    {
        TempDir tmp;
        tmp.Write("a.txt", "1");
        tmp.Write("b.TXT", "22");
        tmp.Write("c.cpp", "333");
        LLFs::MakeDir((tmp / "sub").c_str());

        CHECK(ListDir(tmp.Path()) == std::set<std::string>{"a.txt", "b.TXT", "c.cpp", "sub"});
        CHECK(ListDir(tmp.Path(), "*.*") == std::set<std::string>{"a.txt", "b.TXT", "c.cpp", "sub"});
        CHECK(ListDir(tmp.Path(), "*.txt") == std::set<std::string>{"a.txt", "b.TXT"});  // case-insensitive
        CHECK(ListDir(tmp.Path(), "?.cpp") == std::set<std::string>{"c.cpp"});
    }

    TEST_CASE("entry fields: size, directory bit, write time")
    {
        TempDir tmp;
        tmp.Write("f.dat", "12345");
        LLFs::MakeDir((tmp / "d").c_str());

        LLDirIter iter;
        LLFindData entry;
        const std::string pattern = tmp / "f.dat";
        REQUIRE(iter.First(pattern.c_str(), entry));
        CHECK(std::string(entry.cFileName) == "f.dat");
        CHECK(entry.nFileSizeLow == 5);
        CHECK(entry.nFileSizeHigh == 0);
        CHECK((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0);
        const int64_t age = LLTime::ToTicks(LLTime::NowUtc()) - LLTime::ToTicks(entry.ftLastWriteTime);
        CHECK(age < 60LL * 10000000);
        CHECK(age > -60LL * 10000000);
        CHECK_FALSE(iter.Next(entry));
        CHECK(LLError::Last() == LLErrNoMoreFiles);
        iter.Close();

        LLDirIter iter2;
        REQUIRE(iter2.First((tmp / "d").c_str(), entry));
        CHECK((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
    }

    TEST_CASE("no match fails with file not found")
    {
        TempDir tmp;
        LLDirIter iter;
        LLFindData entry;
        CHECK_FALSE(iter.First((tmp / "*.none").c_str(), entry));
        CHECK(LLError::Last() == LLErrFileNotFound);
    }
}

TEST_SUITE("DirectoryScan")
{
    TEST_CASE("IsSameFile and GetFileId")
    {
        TempDir tmp;
        const std::string a = tmp.Write("a.txt", "A");
        const std::string b = tmp.Write("b.txt", "B");
        CHECK(DirectoryScan::IsSameFile(a.c_str(), a.c_str()));
        CHECK(DirectoryScan::IsSameFile(a.c_str(), (tmp / "sub/../a.txt").c_str()));
        CHECK_FALSE(DirectoryScan::IsSameFile(a.c_str(), b.c_str()));
        CHECK(DirectoryScan::GetFileId(a.c_str()) != -1);
        CHECK(DirectoryScan::GetFileId(a.c_str()) != DirectoryScan::GetFileId(b.c_str()));
        CHECK(DirectoryScan::GetFileId((tmp / "missing").c_str()) == -1);
    }

    // Known bug: two missing files both get id -1, so they compare as the same file.
    TEST_CASE("IsSameFile is false for two different missing files" * doctest::may_fail())
    {
        TempDir tmp;
        CHECK_FALSE(DirectoryScan::IsSameFile((tmp / "x1").c_str(), (tmp / "x2").c_str()));
    }
}

TEST_SUITE("LLSup files")
{
    TEST_CASE("CreateDirectories makes missing parents; nDirs drops trailing parts")
    {
        TempDir tmp;
        const std::string deep = tmp / "a/b/c";
        CHECK(LLSup::CreateDirectories(deep.c_str(), 0, true));
        CHECK(LLPath::IsDirectory(deep.c_str()));

        const std::string forFile = tmp / "x/y/file.txt";
        LLSup::CreateDirectories(forFile.c_str(), 1, true);    // parent of a file path
        CHECK(LLPath::IsDirectory((tmp / "x/y").c_str()));
        CHECK_FALSE(LLPath::PathExists(forFile.c_str()));

        const std::string dry = tmp / "dry/run";
        CHECK_FALSE(LLSup::CreateDirectories(dry.c_str(), 0, false));
        CHECK_FALSE(LLPath::PathExists(dry.c_str()));
    }

    // Known bug: when only the last directory is missing it is created, but the result is false.
    TEST_CASE("CreateDirectories returns true when it creates a single directory" * doctest::may_fail())
    {
        TempDir tmp;
        CHECK(LLSup::CreateDirectories((tmp / "one").c_str(), 0, true));
        CHECK(LLPath::IsDirectory((tmp / "one").c_str()));
    }

    TEST_CASE("RemoveFile, plain and secure")
    {
        TempDir tmp;
        const std::string a = tmp.Write("a.txt", "A");
        CHECK(LLSup::RemoveFile(a.c_str(), false) == 0);
        CHECK_FALSE(LLPath::PathExists(a.c_str()));
        CHECK(LLSup::RemoveFile(a.c_str(), false) != 0);

        const std::string s = tmp.Write("s.txt", "secret");
        CHECK(LLSup::RemoveFile(s.c_str(), false, true) == 0);
        CHECK_FALSE(LLPath::PathExists(s.c_str()));
        CHECK(ListDir(tmp.Path()).empty());              // the renamed temp file is gone too
    }

    TEST_CASE("SetFileModTime from a time and from another file; GetFileInfo")
    {
        TempDir tmp;
        const std::string a = tmp.Write("a.txt", "A");
        const std::string b = tmp.Write("b.txt", "BB");
        LLFileTime t;
        LLTime::FromUnix(1577934245, t);                 // 2020-01-02 03:04:05 UTC
        REQUIRE(LLSup::SetFileModTime(a.c_str(), t));

        LLFileInfo info;
        REQUIRE(LLSup::GetFileInfo(a.c_str(), info));
        CHECK(LLTime::Compare(info.ftLastWriteTime, t) == 0);
        CHECK(info.nFileSizeLow == 1);

        REQUIRE(LLSup::SetFileModTime(b.c_str(), a.c_str()));
        REQUIRE(LLSup::GetFileInfo(b.c_str(), info));
        CHECK(LLTime::Compare(info.ftLastWriteTime, t) == 0);
    }
}

TEST_SUITE("MemMapFile")
{
    TEST_CASE("maps file contents")
    {
        TempDir tmp;
        const std::string content = "0123456789abcdef";
        const std::string path = tmp.Write("m.bin", content);
        MemMapFile map;
        REQUIRE(map.Open(path.c_str()));
        size_t len = content.size();
        const char* view = (const char*)map.MapView(0, len);
        REQUIRE(view != nullptr);
        CHECK(len >= content.size());
        CHECK(std::string(view, content.size()) == content);

        size_t len2 = 4;
        const char* view2 = (const char*)map.MapView(10, len2);
        REQUIRE(view2 != nullptr);
        CHECK(std::string(view2, 4) == "abcd");
        map.Close();
    }

    TEST_CASE("missing and empty files fail to open")
    {
        TempDir tmp;
        MemMapFile map;
        CHECK_FALSE(map.Open((tmp / "none").c_str()));
        const std::string empty = tmp.Write("empty", "");
        MemMapFile map2;
        CHECK_FALSE(map2.Open(empty.c_str()));
    }
}
