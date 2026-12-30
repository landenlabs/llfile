// LLPath (llpath.h), PatternMatch / WildCompare (dirscan.h), llstring helpers.
#include "test_util.h"
#include "llpath.h"
#include "dirscan.h"
#include "llstring.h"
#include <cstring>

TEST_SUITE("LLPath")
{
    TEST_CASE("IsSlash accepts the native separator and '/'")
    {
        CHECK(LLPath::IsSlash('/'));
        CHECK(LLPath::IsSlash(LL_DIR_CHR));
        CHECK_FALSE(LLPath::IsSlash('a'));
        CHECK_FALSE(LLPath::IsSlash(':'));
    }

    TEST_CASE("Join adds exactly one separator")
    {
        CHECK(LLPath::Join("dir", "file.txt") == NP("dir/file.txt"));
        CHECK(LLPath::Join(NP("dir/"), "file.txt") == NP("dir/file.txt"));
        CHECK(LLPath::Join("dir", NP("/file.txt").c_str()) == NP("dir/file.txt"));
        CHECK(LLPath::Join("", "file.txt") == NP("/file.txt"));    // current: empty base gets a separator
    }

    TEST_CASE("JoinBuf always adds the separator and truncates to the buffer")
    {
        char buf[64];
        CHECK(std::string(LLPath::JoinBuf(buf, sizeof(buf), "a", "b")) == NP("a/b"));
        char tiny[4];   // not "small": <windows.h> defines small as char
        LLPath::JoinBuf(tiny, sizeof(tiny), "abc", "def");
        CHECK(std::string(tiny) == NP("abc"));
    }

    TEST_CASE("GetDirectory keeps the drive and the last separator")
    {
        CHECK(LLPath::GetDirectory(NP("a/b/c.txt").c_str()) == NP("a/b/"));
        CHECK(LLPath::GetDirectory("a/b/c.txt") == "a/b/");           // '/' counts everywhere
        CHECK(LLPath::GetDirectory("c.txt") == "");
        CHECK(LLPath::GetDirectory("C:c.txt") == "C:");               // drive rule applies on every OS
#ifdef _WIN32
        CHECK(LLPath::GetDirectory("a/b\\c.txt") == "a/b\\");
        CHECK(LLPath::GetDirectory("C:\\x\\c.txt") == "C:\\x\\");
#else
        CHECK(LLPath::GetDirectory("a/b\\c.txt") == "a/");           // '\\' is a file name character
#endif
    }

    TEST_CASE("GetExtension returns text after the last dot or nullptr")
    {
        CHECK(std::string(LLPath::GetExtension("file.tar.gz")) == "gz");
        CHECK(std::string(LLPath::GetExtension("file.")) == "");
        CHECK(LLPath::GetExtension("file") == nullptr);
        // current: a dot in a directory name counts when the file has no extension
        CHECK(std::string(LLPath::GetExtension(NP("dir.d/file").c_str())) == NP("d/file"));
    }

    TEST_CASE("GetNameAndExt returns the part after the last native separator")
    {
        CHECK(std::string(LLPath::GetNameAndExt(NP("a/b/c.txt").c_str())) == "c.txt");
        CHECK(std::string(LLPath::GetNameAndExt("c.txt")) == "c.txt");
        CHECK(std::string(LLPath::GetNameAndExt(NP("a/b/").c_str())) == "");
    }

    TEST_CASE("GetPathLength is the index of the last separator (0 if none)")
    {
        CHECK(LLPath::GetPathLength("abc") == 0);
        CHECK(LLPath::GetPathLength("a/bc") == 1);
        CHECK(LLPath::GetPathLength(NP("ab/cd/e").c_str()) == 5);
        CHECK(LLPath::GetPathLength("ab/cd\\e") == (LL_DIR_CHR == '\\' ? 5u : 2u));
    }

    TEST_CASE("RemoveLastSlash drops one trailing native separator, no embedded NUL")
    {
        std::string p = NP("a/b/");
        CHECK(LLPath::RemoveLastSlash(p) == NP("a/b"));
        CHECK(p.length() == 3);
        std::string q = "ab";
        CHECK(LLPath::RemoveLastSlash(q) == "ab");
        std::string e;
        CHECK(LLPath::RemoveLastSlash(e) == "");
    }

    TEST_CASE("IsWriteable / IsHidden attribute tests")
    {
        CHECK(LLPath::IsWriteable(FILE_ATTRIBUTE_NORMAL));
        CHECK(LLPath::IsWriteable(INVALID_FILE_ATTRIBUTES));
        CHECK_FALSE(LLPath::IsWriteable(FILE_ATTRIBUTE_READONLY));
        CHECK_FALSE(LLPath::IsWriteable(FILE_ATTRIBUTE_HIDDEN));
        // current: IsHidden returns true when the hidden bit is NOT set (name is inverted)
        CHECK(LLPath::IsHidden(FILE_ATTRIBUTE_NORMAL));
        CHECK_FALSE(LLPath::IsHidden(FILE_ATTRIBUTE_HIDDEN));
    }
}

TEST_SUITE("PatternMatch")
{
    TEST_CASE("literal, ? and *")
    {
        CHECK(PatternMatch("abc", "abc"));
        CHECK_FALSE(PatternMatch("abc", "abcd"));
        CHECK_FALSE(PatternMatch("abcd", "abc"));
        CHECK(PatternMatch("a?c", "abc"));
        CHECK_FALSE(PatternMatch("a?c", "ac"));
        CHECK(PatternMatch("*", ""));
        CHECK(PatternMatch("*", "anything"));
        CHECK(PatternMatch("*.txt", "file.txt"));
        CHECK_FALSE(PatternMatch("*.txt", "file.txt.bak"));
        CHECK(PatternMatch("a*b*c", "aXXbYYc"));
        CHECK(PatternMatch("a*c", "abcbc"));       // backtracks past the first 'c'
        CHECK(PatternMatch("**", "x"));
    }

    TEST_CASE("case-insensitive by default")
    {
        CHECK(PatternMatch("*.TXT", "file.txt"));
        CHECK(PatternMatch("ABC", "abc"));
    }

    TEST_CASE("leading ! negates")
    {
        CHECK_FALSE(PatternMatch("!*.txt", "file.txt"));
        CHECK(PatternMatch("!*.txt", "file.cpp"));
        CHECK(PatternMatch("!", "!"));             // a lone '!' is a literal
    }

    TEST_CASE("WildCompare records the text each wildcard matched")
    {
        std::vector<PatInfo> lst;
        PatInfo info{};
        REQUIRE(WildCompare("*-?.*", "name-1.txt", info, lst));
        REQUIRE(lst.size() == 3);
        const char* raw = "name-1.txt";
        CHECK(std::string(raw + lst[0].rawOff, lst[0].rawLen) == "name");
        CHECK(std::string(raw + lst[1].rawOff, lst[1].rawLen) == "1");
        CHECK(std::string(raw + lst[2].rawOff, lst[2].rawLen) == "txt");
    }
}

TEST_SUITE("llstring")
{
    TEST_CASE("PadRight / PadLeft pad up to padLen and respect the buffer")
    {
        char buf[8] = "ab";
        CHECK(std::string(PadRight(buf, sizeof(buf), 5, '.')) == "ab...");
        char buf2[8] = "ab";
        CHECK(std::string(PadLeft(buf2, sizeof(buf2), 5, '.')) == "...ab");
        char buf3[4] = "ab";
        CHECK(std::string(PadRight(buf3, sizeof(buf3), 10, '.')) == "ab.");   // clamped to maxLen-1
        char buf4[8] = "abcdef";
        CHECK(std::string(PadLeft(buf4, sizeof(buf4), 3, '.')) == "abcdef");  // never truncates
    }

    TEST_CASE("TrimString removes leading and trailing white space")
    {
        char a[] = "  x y \t\n";
        CHECK(std::string(TrimString(a)) == "x y");
        char b[] = "   ";
        CHECK(std::string(TrimString(b)) == "");
        char c[] = "";
        CHECK(std::string(TrimString(c)) == "");
    }

    TEST_CASE("LLStrICmp / LLStrCopy")
    {
        CHECK(LLStrICmp("Hello", "hELLO") == 0);
        CHECK(LLStrICmp("a", "b") < 0);
        char dst[4];
        LLStrCopy(dst, sizeof(dst), "abcdef");
        CHECK(std::string(dst) == "abc");
    }
}
