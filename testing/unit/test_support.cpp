// LLSup helpers (llsupport.h): option parsing, size/time tests, dst-name substitution.
// Option text in llfile is the remainder of argv after the option letter; parsing stops at '\0'
// or sEOCchr ('\01'), which the command line parser puts between arguments.
#include "test_util.h"
#include "llsupport.h"
#include "llpath.h"
#include <cstring>

using namespace LLSup;

TEST_SUITE("LLSup size")
{
    TEST_CASE("ParseSizeOp operators and K/M/G suffixes")
    {
        SizeOp op = eOpNone;
        LONGLONG size = 0;

        const char* in = ">10K";
        const char* rest = ParseSizeOp(in, op, size);
        CHECK(op == eOpGreater);
        CHECK(size == 10 * 1024);
        CHECK(rest == in + 3);              // current: returns at the suffix, not past it

        ParseSizeOp("<2m", op, size);
        CHECK(op == eOpLess);
        CHECK(size == 2LL << 20);

        ParseSizeOp("=1G", op, size);
        CHECK(op == eOpEqual);
        CHECK(size == 1LL << 30);

        ParseSizeOp("e100", op, size);
        CHECK(op == eOpEqual);
        CHECK(size == 100);

        ParseSizeOp("g0x10", op, size);     // strtoul base 0: hex is accepted
        CHECK(op == eOpGreater);
        CHECK(size == 16);
    }

    TEST_CASE("ParseSizeOp unknown operator returns input unchanged")
    {
        SizeOp op = eOpEqual;
        LONGLONG size = 7;
        const char* in = "?5";
        CHECK(ParseSizeOp(in, op, size) == in);
        CHECK(op == eOpEqual);
        CHECK(size == 7);
    }

    TEST_CASE("SizeOperation")
    {
        CHECK(SizeOperation(5, eOpNone, 0));
        CHECK(SizeOperation(5, eOpEqual, 5));
        CHECK_FALSE(SizeOperation(5, eOpEqual, 6));
        CHECK(SizeOperation(6, eOpGreater, 5));
        CHECK_FALSE(SizeOperation(5, eOpGreater, 5));
        CHECK(SizeOperation(4, eOpLess, 5));
        CHECK_FALSE(SizeOperation(5, eOpLess, 5));
        CHECK(SizeOperation(5, eOpNotEqual, 5));    // current: NotEqual is not implemented, always passes
    }

    TEST_CASE("SizeToString")
    {
        CHECK(std::string(SizeToString(0)) == "0");
        CHECK(std::string(SizeToString(1024)) == "1024");           // > KB, not >=
        CHECK(std::string(SizeToString(1536)) == "1.5(KB)");
        CHECK(std::string(SizeToString(3 * 1024 * 1024 + 1)) == "3.0(MB)");
    }
}

TEST_SUITE("LLSup time")
{
    static int64_t Seconds(const LLFileTime& ft) { return LLTime::ToTicks(ft) / 10000000LL; }

    TEST_CASE("ParseTime now / relative")
    {
        LLFileTime now = LLTime::NowUtc();
        LLFileTime ft;

        const char* in = "now";
        REQUIRE(ParseTime(in, ft));
        CHECK(*in == '\0');
        CHECK(std::llabs(Seconds(ft) - Seconds(now)) <= 2);

        in = "-2h";
        REQUIRE(ParseTime(in, ft));
        CHECK(std::llabs(Seconds(ft) - (Seconds(now) - 2 * 3600)) <= 2);

        in = "1.5d";
        REQUIRE(ParseTime(in, ft));
        CHECK(std::llabs(Seconds(ft) - (Seconds(now) + 36 * 3600)) <= 2);

        in = "30m";
        REQUIRE(ParseTime(in, ft));
        CHECK(std::llabs(Seconds(ft) - (Seconds(now) + 30 * 60)) <= 2);

        in = "5x";
        CHECK_FALSE(ParseTime(in, ft));
    }

    TEST_CASE("ParseTime yyyy:mm:dd:hh:mm:ss fields")
    {
        LLFileTime ft;
        const char* in = "2020:01:02:03:04:05";
        REQUIRE(ParseTime(in, ft));
        CHECK(*in == '\0');

        // current: the fields go through _mkgmtime, so they are taken as UTC (not local time)
        LLSysTime st;
        REQUIRE(LLTime::ToSystemTime(ft, st));
        CHECK(st.wYear == 2020);
        CHECK(st.wMonth == 1);
        CHECK(st.wDay == 2);
        CHECK(st.wHour == 3);
        CHECK(st.wMinute == 4);
        CHECK(st.wSecond == 5);
    }

    TEST_CASE("ParseTimeOp fields and operator")
    {
        bool valid = false;
        TimeFields fields = eTestNoTime;
        SizeOp op = eOpNone;
        LLFileTime ft;

        ParseTimeOp("=mcGnow", valid, fields, op, ft);
        CHECK(valid);
        CHECK(fields == TimeFields(eTestModifyTime | eTestCreationTime));
        CHECK(op == eOpGreater);

        ParseTimeOp("a<-1h", valid, fields, op, ft);
        CHECK(valid);
        CHECK(fields == eTestAccessTime);
        CHECK(op == eOpLess);

        ParseTimeOp("mX", valid, fields, op, ft);
        CHECK_FALSE(valid);
    }

    TEST_CASE("TimeOperation tests any selected field")
    {
        LLFindData entry{};
        LLTime::FromUnix(1000, entry.ftLastWriteTime);
        LLTime::FromUnix(2000, entry.ftCreationTime);
        LLTime::FromUnix(3000, entry.ftLastAccessTime);
        LLFileTime ref;
        LLTime::FromUnix(1500, ref);

        CHECK(TimeOperation(&entry, eOpLess, eTestModifyTime, ref));
        CHECK_FALSE(TimeOperation(&entry, eOpGreater, eTestModifyTime, ref));
        CHECK(TimeOperation(&entry, eOpGreater, TimeFields(eTestModifyTime | eTestCreationTime), ref));
        CHECK(TimeOperation(&entry, eOpNone, eTestNoTime, ref));
        LLTime::FromUnix(3000, ref);
        CHECK(TimeOperation(&entry, eOpEqual, eTestAccessTime, ref));
        CHECK_FALSE(TimeOperation(&entry, eOpEqual, eTestModifyTime, ref));
    }

    TEST_CASE("FileTimeDifference is signed (ft1 - ft2) / resolution")
    {
        LLFileTime t1, t2;
        LLTime::FromUnix(100, t1);
        LLTime::FromUnix(160, t2);
        const ULONGLONG oneSecond = 10000000ULL;
        CHECK(FileTimeDifference(t2, t1, oneSecond) == 60);
        CHECK(FileTimeDifference(t1, t2, oneSecond) == -60);
        CHECK(FileTimeDifference(t1, t1, oneSecond) == 0);
    }

    TEST_CASE("LLTime Unix round trip and Compare")
    {
        LLFileTime a, b;
        LLTime::FromUnix(0, a);
        CHECK(LLTime::ToTicks(a) == 116444736000000000LL);      // 1970-01-01 in 100ns since 1601
        LLTime::FromUnix(1, b);
        CHECK(LLTime::Compare(a, b) < 0);
        CHECK(LLTime::Compare(b, a) > 0);
        CHECK(LLTime::Compare(a, a) == 0);

        LLSysTime st;
        REQUIRE(LLTime::ToSystemTime(a, st));
        CHECK(st.wYear == 1970);
        LLFileTime back;
        REQUIRE(LLTime::FromSystemTime(st, back));
        CHECK(LLTime::Compare(a, back) == 0);
    }
}

TEST_SUITE("LLSup parse")
{
    TEST_CASE("ParseList splits on , and ; up to the end of the option")
    {
        StringList lst;
        const char* in = "=*.exe,*.lib;p???.dat" sEOCstr "next";
        const char* rest = ParseList(in, lst, nullptr);
        REQUIRE(lst.size() == 3);
        CHECK(lst[0] == "*.exe");
        CHECK(lst[1] == "*.lib");
        CHECK(lst[2] == "p???.dat");
        CHECK(*rest == sEOCchr);

        StringList empty;
        const char* noEq = "abc";
        CHECK(ParseList(noEq, empty, nullptr) == noEq - 1);   // no '=': steps back one
        CHECK(empty.empty());
    }

    TEST_CASE("PatternListMatches")
    {
        StringList lst{"*.cpp", "*.h"};
        CHECK(PatternListMatches(lst, "a.cpp"));
        CHECK(PatternListMatches(lst, "a.H"));
        CHECK_FALSE(PatternListMatches(lst, "a.txt"));
        StringList none;
        CHECK_FALSE(PatternListMatches(none, "a"));
        CHECK(PatternListMatches(none, "a", true));

        RegexList re{std::regex("^ab+c$")};
        CHECK(PatternListMatches(re, std::string("abbbc")));
        CHECK_FALSE(PatternListMatches(re, std::string("ac")));
    }

    TEST_CASE("ParseAttributes")
    {
        DWORD attr = 0;
        ParseAttributes("=rhs", attr, nullptr);
        CHECK(attr == (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM));
        ParseAttributes("=N", attr, nullptr);
        CHECK(attr == FILE_ATTRIBUTE_NORMAL);
        const char* bad = "=rx";
        CHECK(*ParseAttributes(bad, attr, nullptr) == 'x');   // stops at the bad letter
    }

    TEST_CASE("ParseNum returns the last digit consumed")
    {
        uint u = 0;
        const char* in = "=42,";
        CHECK(*ParseNum(in, u, nullptr) == '2');
        CHECK(u == 42);

        long l = 0;
        ParseNum("=-7", l, nullptr);
        CHECK(l == -7);

        long long ll = 0;
        ParseNum("=12345678901", ll, nullptr);
        CHECK(ll == 12345678901LL);

        uint keep = 5;
        const char* noNum = "=x";
        CHECK(ParseNum(noNum, keep, nullptr) == noNum);       // no digits: unchanged
        CHECK(keep == 0);                                     // current: strtoul result still stored
    }

    TEST_CASE("CompareRhsBits / CompareDeviceBits")
    {
        CHECK(CompareRhsBits(FILE_ATTRIBUTE_READONLY, 0));
        CHECK(CompareRhsBits(FILE_ATTRIBUTE_READONLY, FILE_ATTRIBUTE_READONLY));
        CHECK_FALSE(CompareRhsBits(FILE_ATTRIBUTE_ARCHIVE, FILE_ATTRIBUTE_HIDDEN));
        CHECK(CompareRhsBits(FILE_ATTRIBUTE_ARCHIVE, FILE_ATTRIBUTE_NORMAL));
        CHECK_FALSE(CompareRhsBits(FILE_ATTRIBUTE_HIDDEN, FILE_ATTRIBUTE_NORMAL));

        CHECK(CompareDeviceBits(FILE_ATTRIBUTE_DIRECTORY, FILE_ATTRIBUTE_DIRECTORY));
        CHECK_FALSE(CompareDeviceBits(FILE_ATTRIBUTE_NORMAL, FILE_ATTRIBUTE_DIRECTORY));
        CHECK(CompareDeviceBits(FILE_ATTRIBUTE_ARCHIVE, FILE_ATTRIBUTE_NORMAL));  // no device bits = normal
    }
}

TEST_SUITE("LLSup rename tokens")
{
    TEST_CASE("ReplaceString skips a leading separator in the added text")
    {
        std::string s = "abcdef";
        CHECK(ReplaceString(s, 1, 2, "XY", 2) == "aXYdef");
        std::string t = "abc";
        CHECK(ReplaceString(t, 0, 1, NP("/Z").c_str(), 2) == "Zbc");
    }

    TEST_CASE("ReplaceDstWithSrc #n directory parts, #b #e #n #f #d")
    {
        const std::string src = NP("d1/d2/name.ext");
        auto R = [&](const char* dst) {
            std::string out = dst;
            std::vector<char> buf(src.begin(), src.end());
            buf.push_back('\0');                    // #l/#u/#c modify the source in place
            ReplaceDstWithSrc(out, buf.data(), LL_DIR_SLASH);
            return out;
        };

        CHECK(R("#0") == "d1");
        CHECK(R("#1") == "d2");
        CHECK(R("#2") == "name.ext");
        CHECK(R("#9") == "name.ext");               // past the end: last part
        CHECK(R("#-1") == "name.ext");
        CHECK(R("x_#b.bak") == "x_name.bak");
        CHECK(R("#e") == "ext");
        CHECK(R("#n") == "name.ext");
        CHECK(R("#f") == src);
        CHECK(R("#d") == NP("d1/d2"));
        CHECK(R("#q#n#q") == "\"name.ext\"");
        CHECK(R("plain") == "plain");

        std::string keep = "nothing";
        CHECK_FALSE(ReplaceDstWithSrc(keep, src.c_str(), LL_DIR_SLASH));
    }

    TEST_CASE("ReplaceDstWithSrc case tokens change the name")
    {
        std::string src = NP("dir/MyFile.TXT");     // #l/#u/#c modify the source in place
        std::string out = "#l#n";
        ReplaceDstWithSrc(out, &src[0], LL_DIR_SLASH);
        CHECK(out == "myfile.txt");

        std::string src2 = "myFILE.txt";
        std::string out2 = "#c#n";
        ReplaceDstWithSrc(out2, &src2[0], LL_DIR_SLASH);
        CHECK(out2 == "Myfile.txt");
    }

    // Known bug: with a directory in the source, #c upper-cases the separator in front of the
    // name (pName points at it) instead of the name's first letter, so the result is all lower.
    TEST_CASE("ReplaceDstWithSrc #c capitalizes a name that has a directory" * doctest::may_fail())
    {
        std::string src = NP("dir/myFILE.txt");
        std::string out = "#c#n";
        ReplaceDstWithSrc(out, &src[0], LL_DIR_SLASH);
        CHECK(out == "Myfile.txt");
    }

    TEST_CASE("ReplaceDstWithSrc base without extension")
    {
        std::string out = "#b-#e.";
        ReplaceDstWithSrc(out, "noext", LL_DIR_SLASH);
        CHECK(out == "noext-.");
    }

    TEST_CASE("ReplaceDstStarWithSrc *n uses the text each wildcard matched")
    {
        std::string dst = "*2_*1.txt";
        CHECK(ReplaceDstStarWithSrc(dst, "abc-123.log", NP("dir/*-*.log").c_str(), LL_DIR_SLASH));
        CHECK(dst == "123_abc.txt");

        std::string last = "*9";
        ReplaceDstStarWithSrc(last, "abc-123.log", "*-*.log", LL_DIR_SLASH);
        CHECK(last == "123");

        std::string bare = "x*";                     // '*' without a number is left alone
        CHECK_FALSE(ReplaceDstStarWithSrc(bare, "abc", "*", LL_DIR_SLASH));
        CHECK(bare == "x*");
    }
}
