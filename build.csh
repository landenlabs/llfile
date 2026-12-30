#!/bin/csh -f
#
# Build llfile on macOS / Linux.
#
#   build.csh [release|debug] [direct] [clean] [test]
#
#   macOS default : xcodebuild -project llfile.xcodeproj  -> DerivedData/Build/Products/<Config>/llfile
#   direct (or Linux): compile with c++ directly          -> build/<config>/llfile
#   clean         : remove build output first
#   test          : direct build, then build and run the doctest unit tests (testing/unit)
#                   -> build/<config>/llfile-tests   (extra doctest args: setenv LLTEST_ARGS "...")
#
# Windows builds use build.bat / llfile-ms/llfile.sln.

set app=llfile
set config=release
set direct=0
set clean=0
set test=0

foreach arg ($argv)
    switch ($arg)
    case release:
        set config=release
        breaksw
    case debug:
        set config=debug
        breaksw
    case direct:
        set direct=1
        breaksw
    case clean:
        set clean=1
        breaksw
    case test:
        set test=1
        set direct=1
        breaksw
    default:
        echo "Unknown option: $arg"
        echo "Usage: build.csh [release|debug] [direct] [clean] [test]"
        exit 1
    endsw
end

set root=`dirname $0`
cd $root
set root=`pwd`

if (`uname` != Darwin) set direct=1

# ---- Xcode
if ($direct == 0) then
    if ($config == debug) then
        set xcConfig=Debug
    else
        set xcConfig=Release
    endif
    set actions=build
    if ($clean == 1) set actions="clean build"
    xcodebuild -project ${app}.xcodeproj -scheme $app -configuration $xcConfig -derivedDataPath DerivedData $actions
    set rc=$status
    if ($rc != 0) then
        echo "---- Build failed"
        exit 1
    endif
    echo "---- Program ${root}/DerivedData/Build/Products/${xcConfig}/${app}"
    exit 0
endif

# ---- Direct compile
if ($?CXX == 0) setenv CXX c++
if ($?CC == 0) setenv CC cc

set out=build/${config}
set obj=${out}/obj
if ($clean == 1) rm -rf $out
mkdir -p $obj/zip

if ($config == debug) then
    set opt="-g -O0 -D_DEBUG"
else
    set opt="-O2 -DNDEBUG"
endif
set warn="-Wall -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-function -Wno-sign-compare -Wno-unknown-pragmas -Wno-missing-braces"

# ZipLib + zlib + bzip2 + lzma, built once into a static library (clean to rebuild).
set ziplib=${out}/libziplib.a
if (! -e $ziplib) then
    echo "---- ZipLib"
    set zsrc=(ZipLib/*.cpp ZipLib/detail/*.cpp)
    set csrc=(ZipLib/extlibs/zlib/*.c ZipLib/extlibs/bzip2/*.c ZipLib/extlibs/lzma/unix/*.c)
    foreach f ($zsrc)
        set o=${obj}/zip/`echo $f | tr / _`.o
        $CXX -std=c++20 $opt -w -c $f -o $o
        if ($status != 0) exit 1
    end
    foreach f ($csrc)
        set o=${obj}/zip/`echo $f | tr / _`.o
        $CC $opt -w -D_7ZIP_ST -c $f -o $o
        if ($status != 0) exit 1
    end
    ar rcs $ziplib ${obj}/zip/*.o
endif

# llfile sources: same list as llfile-ms/llfile.vcxproj.
set src=( \
    llfile/dirscan.cpp llfile/hash.cpp llfile/llbase.cpp llfile/llcmp.cpp \
    llfile/llcopy.cpp llfile/lldel.cpp llfile/lldir.cpp llfile/lldirSort.cpp \
    llfile/llexec.cpp llfile/llfile.cpp llfile/llfind.cpp llfile/llinfo.cpp \
    llfile/llmove.cpp llfile/llmsg.cpp llfile/llpath.cpp llfile/llprintf.cpp \
    llfile/llreplace.cpp llfile/llsize.cpp llfile/llsupport.cpp llfile/llstring.cpp \
    llfile/MemMapFile.cpp llfile/Security.cpp llfile/Compress/compress.cpp \
    llfile/platform/llerror.cpp llfile/platform/lltime.cpp llfile/platform/llconsole.cpp \
    llfile/platform/llprocess.cpp llfile/platform/lltrash.cpp llfile/platform/llfs.cpp \
    llfile/platform/lldiriter.cpp llfile/platform/llsecurity.cpp )

echo "---- llfile ($config)"
set failed=0
set objs=()
foreach f ($src)
    set o=${obj}/`echo $f | tr / _`.o
    $CXX -std=c++20 $opt $warn -Illfile -Illfile/platform -c $f -o $o
    if ($status != 0) set failed=1
    set objs=($objs $o)
end
$CC $opt -w -c llfile/Compress/minilzo.c -o ${obj}/minilzo.o
if ($status != 0) set failed=1
if ($failed == 1) then
    echo "---- Compile failed"
    exit 1
endif

$CXX -o ${out}/${app} $objs ${obj}/minilzo.o $ziplib -lpthread
if ($status != 0) then
    echo "---- Link failed"
    exit 1
endif
echo "---- Program ${root}/${out}/${app}"

if ($test == 0) exit 0

# ---- Unit tests: every llfile object except llfile.cpp (main), plus testing/unit/*.cpp.
echo "---- Unit tests ($config)"
mkdir -p ${obj}/unit
set tobjs=()
foreach o ($objs)
    if ("$o" != "${obj}/llfile_llfile.cpp.o") set tobjs=($tobjs $o)
end
foreach f (testing/unit/*.cpp)
    set o=${obj}/unit/`basename $f`.o
    $CXX -std=c++20 $opt $warn -Illfile -Illfile/platform -Itesting/unit -c $f -o $o
    if ($status != 0) set failed=1
    set tobjs=($tobjs $o)
end
if ($failed == 1) then
    echo "---- Unit test compile failed"
    exit 1
endif
$CXX -o ${out}/${app}-tests $tobjs ${obj}/minilzo.o $ziplib -lpthread
if ($status != 0) then
    echo "---- Unit test link failed"
    exit 1
endif
if ($?LLTEST_ARGS == 0) setenv LLTEST_ARGS ""
${out}/${app}-tests $LLTEST_ARGS
exit $status
