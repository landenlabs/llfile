# llfile – Multi-OS (Windows / macOS / Linux) Plan

Status: **planning** – written 2026-12-14 on macOS after reviewing the source tree (v6.12.10).
Next step: **Phase 1 (tests) on a Windows machine.**

## How to use this document (for Claude on the Windows laptop)

1. Pull the repo, open Claude Code at the repo root, and say:
   *"Read `multi-os-plan.md` and implement Phase 1."*
2. Work on a branch (e.g. `multi-os/phase1-tests`), never directly on `main`.
3. Phase 1 must **not change any product code** in `llfile/`. It only adds tests, test scripts,
   a test project, and a CI workflow. If a test exposes a bug, record it (see "Known bugs" below);
   do not fix it in Phase 1.
4. Commit in small steps; each commit should leave `build.bat nodist` and the test runner green.
5. When Phase 1 is done, update the **Progress log** at the bottom of this file.

---

## 1. Goal and strategy

Make llfile build and run on Windows, macOS and Linux from one source tree.

Strategy (agreed):

1. **Lock down current Windows behavior with tests first** (golden-output CLI tests + unit tests).
2. **Restructure the Windows code** so platform-specific code is isolated behind typedefs and
   helper classes – with *zero* behavior change, verified by the tests after every step.
3. **Only then** add the macOS/Linux implementations (`#else` halves of the helpers) and Unix builds.

Rule for `#ifdef`: platform conditionals live in a small platform layer (~8 files). Command files
(`llcopy.cpp`, `lldir.cpp`, …) only get an `#ifdef` where a feature is impossible on a platform,
and that branch prints "not supported on this platform". Use the macro `HAVE_WIN`, matching the
sibling `../llcommon` library (`ll_stdhdr.hpp`).

## 2. Findings from the code review

- ~16K lines of own code in `llfile/` (ZipLib, zlib, bzip2, lzma, minilzo are already portable).
- 25 files include `<windows.h>` directly. Rough counts: `WIN32_FIND_DATA` 88, `DWORD` ~160,
  `HANDLE` 75, `GetLastError` 53, `FILE_ATTRIBUTE_*` 101, `FILETIME` 41, console color `WORD` ~200.
- **The central coupling is `WIN32_FIND_DATA`.** `DirectoryScan` (dirscan.cpp) passes it to
  `LLBase::ProcessEntry()` of all 11 commands; `FilterDir`, `LLDirSort`/`LLDirEntry`,
  `TimeOperation`, `ReadFileList`, `MakeDstPath` all take it. Its fields (`cFileName`,
  `nFileSizeLow/High`, `ftLastWriteTime`, `dwFileAttributes`, …) are read ~200 times.
- Win32 usage by file: `lldir.cpp` ~160, `llsupport.cpp` ~150, `llcmp.cpp` 58, `llinfo.cpp` 50,
  everything else ≤ ~30.
- MSVC-isms: `sprintf_s`, `strcpy_s`, `strncpy_s`, `_stricmp`, `_strnicmp`, `_snprintf`,
  `_splitpath`, `_MAX_DIR`, `ARRAYSIZE`, `_getch`/`_kbhit` (`<conio.h>`), `#pragma warning`,
  `#define byte win_byte_override`, `std::format` (llinfo, llsize – needs Xcode 15+/GCC 13+).
- Backslash literals: ~180 source lines contain `\\`:

  | Kind | ~Lines | Action |
  |---|---|---|
  | Help/usage text (`c:\foo` examples) | 115 | leave; later make help text per-platform |
  | `'\\'` char literals | 26 | `LLPath::sDirChr()` / new `LLPath::IsSlash(c)` |
  | Path building (`"%s\\%s"`, `"\\*"`) | ~40 | `LLPath::Join()`, `LLPath::sDirSlash` |
  | Regex / escape handling (llprintf, llreplace) | ~10 | **do not touch** – these are escapes |
  | UNC/device (`\\.\PhysicalDrive`, `\\?\`) | 2 | Windows-only, stays inside `#ifdef` |

  Note `LLPath` (llpath.h) already has `sDirSlash`, `sDirChr()`, `Join()` – extend it rather than
  inventing a new class. `m_separators("/\\")` in `LLBase` is a *field-separator list* for `#n`
  selection – keep both characters.
- The existing `.bat` test scripts (`llfile-test.bat`, `make-test*.bat`) are interactive demos
  (`pause`, `cls`) – not usable as automated tests, but useful for picking test cases.
- The command can be selected without installing aliases: `llfile.exe -x<c> ...`
  (`-xd` dir, `-xc` copy, `-xm` move, `-xr` delete, `-xo` compare, `-xe` exec, `-xf` find,
  `-xw` where, `-xp` printf, `-xg` grep/replace, `-xs` size, `-xx` query/info, `-xi` install,
  `-xu` uninstall). Tests should always use this form.
- Several commands print elapsed time / rates (`GetTickCount` in llcopy, llmove, llexec, llinfo,
  llsize) – tests must normalize these.
- `code-analysis.md` lists known bugs, several still open (see "Known bugs").

## 3. Feature portability matrix (for later phases)

| Command | macOS/Linux | Notes |
|---|---|---|
| cmp, find, grep/replace, printf | ✅ full | mostly portable once the platform layer exists |
| dir | ✅ core, 🟡 extras | owner/perm → `getpwuid` + mode bits; hard-link count → `st_nlink`; ADS (`BackupRead`) → xattr (optional); sparse/compressed/encrypted ❌ |
| dir `-W` watch | 🟡 per-OS | `ReadDirectoryChanges` → inotify (Linux) / FSEvents or kqueue (macOS) – can defer |
| copy, move | ✅ | `CopyFileEx` progress → own copy loop; `MoveFileEx` → `rename` + cross-device copy/unlink; `MOVEFILE_DELAY_UNTIL_REBOOT` ❌ |
| del | ✅ / 🟡 | recycle bin (`SHFileOperation`) → `~/.Trash` (macOS), freedesktop Trash (Linux); delete-on-reboot ❌ |
| exec | ✅ | `CreateProcess`/`cmd /c` → `posix_spawn` + `/bin/sh -c` (or `execvp` argv, which also fixes the injection issue); `ShellExecute` → `open`/`xdg-open` |
| info | ❌ mostly | PE version resources, Authenticode (`WinVerifyTrust`, `CryptCAT*`) Windows-only; raw PE header parsing could be made portable |
| size | 🟡 rewrite | WMI / SetupDi / `DeviceIoControl` Windows-only → `statvfs` + `getmntinfo` (macOS) / `/proc/mounts` (Linux) |
| install/uninstall | ✅ small | drop `.exe`; **aliases collide with Unix tools**: `ld` (linker), `cmp`, `w`, `printf`, `grep` → skip or prefix on Unix |
| Wow64 redirection | n/a | no-op |

## 4. Phases and effort

| Phase | Work | Days |
|---|---|---|
| **1** | **Tests: golden CLI harness + unit-test project + CI (Windows)** | **4–6** |
| 2 | (Optional) fix open bugs from `code-analysis.md`, one commit each, re-bless golden output intentionally | 2–4 |
| 3 | Type aliases only (`llplatform.h`), no behavior change | 3 |
| 4 | Path separators → `LLPath` helpers | 2–3 |
| 5 | MSVC-isms → standard C/C++ (still builds on Windows) | 1–2 |
| 6 | Helper classes, Windows implementation only; migrate commands one at a time | 8–10 |
| 7 | macOS/Linux implementations, CMake/Makefile/Xcode build, CI jobs | 10–15 |
| 8 | (Optional) Unix versions of watch, trash, xattr, disk list, owner | 8–9 |

Every phase from 3 on must keep the Phase 1 golden tests **byte-identical** on Windows.

---

## 5. Phase 1 – detailed specification (do this on Windows)

### 5.1 Layout to create

```
tests/
  README.md                  how to run / update tests
  fixture/
    make-fixture.ps1         builds a deterministic test tree in a given directory
  golden/
    cases.json               list of test cases (see 5.3)
    expected/<case>.out      blessed normalized stdout+stderr
    expected/<case>.tree     blessed tree snapshot (mutating commands only)
  run-golden.ps1             runner: compare, or -Update to re-bless
  unit/
    doctest.h                single-header doctest (https://github.com/doctest/doctest, MIT)
    test_main.cpp
    test_*.cpp
llfile-ms/llfile-tests.vcxproj   unit-test console app, added to llfile.sln
.github/workflows/test.yml       new workflow (do NOT modify build.yml, see 5.6)
```

Use PowerShell (`pwsh` if present, else `powershell.exe`) for scripts – it is on
`windows-latest` runners and handles timestamps/attributes cleanly.

### 5.2 Fixture (`make-fixture.ps1 -Root <dir>`)

Deterministic: same names, same bytes, same timestamps every run. Build fresh for every
mutating test case (copy/move/del/replace) so cases don't affect each other.

Contents (adjust as needed, but keep it small – a few dozen files):

- Files with and without extensions: `a.txt`, `b.TXT`, `c.log`, `Makefile`, `README`,
  `data.bin` (binary bytes 0..255 repeated), `empty.txt` (0 bytes), `big.dat` (~200 KB pattern).
- Names with spaces and dots: `my file.txt`, `archive.tar.gz`, `.hidden-name`.
- Nested dirs 3+ levels deep: `dir1\sub1\deep1\f.txt`, `dir2\…`, an empty dir `emptyDir`.
- Pairs for cmp: `cmp\left\` and `cmp\right\` with identical, different-content,
  different-size, left-only and right-only files.
- Text files for grep/replace with known lines (include lines matching `^`, `$`, case variants).
- Attributes: one read-only file, one hidden file, one system+hidden file.
- Fixed timestamps on everything: set `CreationTime`, `LastWriteTime`, `LastAccessTime` to fixed
  dates (e.g. a spread of dates in 2020–2024) **after** writing all content, files first, then
  directories deepest-first (writing a child changes the parent dir's mtime).
- Links (create if permitted, otherwise skip and mark the dependent cases as skipped):
  a hard link (`New-Item -ItemType HardLink`, no admin needed), a junction (`mklink /J`, no admin
  needed), a file symlink (needs Developer Mode or admin – optional).
- Optionally one non-ASCII name (e.g. `café.txt`) – the app is MultiByte, so record whatever the
  current behavior is; it's a characterization test, not a spec.

### 5.3 Test cases (`cases.json`)

Each case:

```json
{
  "name": "dir-recurse-size-sort",
  "cmd": "-xd",
  "args": ["-r", "-ss", "."],
  "cwd": "fixture",
  "stdin": null,
  "mutates": false,
  "skipIf": null
}
```

- Runner invokes `llfile.exe <cmd> <args...>` with `cwd` relative to the fixture root.
- Prefer **relative paths** in args so output doesn't contain the temp path.
- `mutates: true` → fresh fixture, and after the run also save a tree snapshot (see 5.4).
- Record the **exit code** in the `.out` file (first line `exit=<n>`), many commands use it.

How to choose cases: read each command's `sHelp[]` text (`llcmp.cpp:55`, `lldel.cpp:39`,
`llcopy.cpp:45`, `lldir.cpp:73`, `llexec.cpp:52`, `llfind.cpp:41`, `llinfo.cpp:73`,
`llmove.cpp:48`, `llprintf.cpp:62`, `llsize.cpp:56`, `llreplace.cpp:151`, base options in
`llbase.cpp` `ParseBaseCmds`) and cover every option at least once, common combinations more.
Target ~150–250 cases total. Minimum coverage:

| Command | Must cover |
|---|---|
| dir `-xd` | default, `-r`, each sort key (name/ext/size/date, inc/dec), wide output, attribute display, `-L` links, `-A=rhs`, `-F`/`-D` filters, `-X` exclude, `-Z` size ops, `-T` time ops (use absolute dates, not `now`), `-P` regex, `-G` grep, depth limit, `-I=<file>` input list, `-I=-` stdin |
| find `-xf` / where `-xw` | patterns, recurse, size/time filters, `-E` exit options |
| cmp `-xo` | identical / differ / size-differ / left-only / right-only, text mode `-t`, `-E` exit options |
| grep/replace `-xg` | match, case-insensitive, line/match counts, before/after context, hide options, replace with backup, in-place replace (`-g=Ui`) – check tree snapshot and file contents |
| printf `-xp` | `%s`, `%#`, padding/width, escapes `\n \t \g`, `-e=` env listing (set a known env var in the runner), `-p` with no input |
| copy `-xc` | file→dir, dir tree `-r`, `#n`/`*` destination patterns, overwrite rules (`-f`, `-o`, `-O`), read-only source, `-n` dry run, hard link mode |
| move `-xm` | same shape as copy, plus rename-in-place and patterns |
| del `-xr` | files, `-r` dirs, read-only with force, `-n` dry run, junction skip (`-j`). **Never** test recycle-bin delete or delete-on-reboot |
| exec `-xe` | `cmd /c echo` over matched files, quoting `-Q`, `-C=0` |
| info `-xx` | run on the built `llfile.exe` and on a non-PE file; normalize version/date/signature lines |
| size `-xs` | smoke only: exits 0 and prints something (output is machine-dependent) – don't compare content |
| general | `-?` help for each command (catches accidental help-text changes), unknown option error, `-xq`/unknown `-x` error |

Skip in Phase 1: `-W` watch, install/uninstall, anything needing admin, anything interactive
(prompts `-p`, keyboard pause) unless driven via stdin and deterministic.

### 5.4 Normalization (in `run-golden.ps1`, applied before compare and before bless)

- Replace the absolute fixture root (and its 8.3 short form, both slash styles) with `<ROOT>`.
- Replace elapsed-time / rate fragments (seconds, ms, MB/s) with `<TIME>` – find exact formats
  in llcopy.cpp:261/297, llmove.cpp:248, llexec.cpp:275, llinfo.cpp:599, llsize.cpp:814.
- Replace version string `v6.12.10…` / `__DATE__` with `<VERSION>`.
- Replace volume serial numbers, free-space numbers, current date/time if they appear.
- Normalize line endings to `\n`.
- Keep it as a short, explicit list of regexes in the script; each one commented with the source
  line that produces it. Do not normalize anything else – over-normalizing hides regressions.

Tree snapshot (`.tree`), generated by PowerShell, not by llfile: sorted relative paths with
size, `LastWriteTime` (UTC, ISO), attributes, and SHA-256 of content for files.

Note: reading files can change `LastAccessTime`; avoid access-time tests or reset atime first.

### 5.5 Runner behavior (`run-golden.ps1`)

```
run-golden.ps1 [-Exe <path to llfile.exe>] [-Filter <name wildcard>] [-Update] [-KeepTemp]
```

- Default `-Exe`: newest `llfile-ms\**\Release\llfile.exe` (same lookup as `build.bat`).
- Build the fixture under `$env:TEMP\llfile-golden\<case>`.
- Capture stdout and stderr (merged, in order) and the exit code.
- Compare to `expected/`; on mismatch print a unified diff and continue; exit code = number of
  failures. `-Update` writes new expected files (used only for the initial bless and for
  intentional behavior changes).
- Must run twice in a row with zero diffs (proves determinism) before the first bless is committed.

### 5.6 Unit tests (`llfile-tests.vcxproj`, doctest)

- Console app; compiles the llfile sources **except** `llfile.cpp` (has `main`), plus
  `tests/unit/*.cpp`. Same settings as `llfile.vcxproj` (C++20, MultiByte, x64, Debug+Release).
  If something in llfile.cpp is needed, move it out only if trivial – otherwise skip testing it
  for now (product code changes belong to later phases).
- Initial targets (pure logic, also the first things to verify on macOS later):
  - `LLPath::Join`, `GetExtension`, `GetNameAndExt`, `RemoveLastSlash`, `GetPathLength` (llpath.h)
  - `PatternMatch`, `WildCompare` (dirscan.h)
  - `LLSup::ParseSizeOp`, `SizeOperation`, `ParseTimeOp`, `ParseTime`, `TimeOperation`,
    `FileTimeDifference`, `UnixTimeToFileTime`, `ParseList`, `PatternListMatches`,
    `ParseAttributes`, `ParseNum`, `ReplaceString`, `ReplaceDstWithSrc`,
    `ReplaceDstStarWithSrc`, `CompareRhsBits`, `CompareDeviceBits`, `SizeToString` (llsupport.h)
  - lstring / llstring helpers, `LocaleFmt`, `SharePtr` ref counting, `hash`
  - File helpers against a temp dir: `CreateDirectories`, `RemoveFile`, `SetFileModTime`,
    `GetFileInfo`, `DirectoryScan` enumeration order/filters, `DirectoryScan::IsSameFile`,
    `GetFileId`, `MemMapFile` open/read.
- Tests document **current** behavior. Where current behavior is a known bug, write the test for
  the *correct* behavior and mark it with doctest `* doctest::may_fail()` plus a comment pointing
  at the `code-analysis.md` item, so Phase 2 fixes flip it to passing.

### 5.7 CI (`.github/workflows/test.yml`)

- **New file. Do not edit `build.yml`**: it publishes releases (its `release` job has a
  `refs/heads/main` → "latest" release branch); adding a push trigger there would start
  publishing releases on every push.
- Triggers: `push` (all branches), `pull_request`.
- Job on `windows-latest`: setup-msbuild → build `llfile.sln` Release x64 (`/p:PlatformToolset=v143`)
  → run `llfile-tests.exe` → run `tests\run-golden.ps1`. Upload diffs as an artifact on failure.
- Later phases add `macos-latest` and `ubuntu-latest` jobs to this same workflow.

### 5.8 Phase 1 done when

- [ ] `make-fixture.ps1` produces identical trees on repeated runs.
- [ ] ≥150 golden cases blessed; two consecutive runs show zero diffs.
- [ ] Unit test project builds in Debug and Release; all non-`may_fail` tests pass.
- [ ] `test.yml` green on GitHub.
- [ ] `tests/README.md` explains run / update / add-a-case.
- [ ] No changes under `llfile/` (product code) – check with `git diff --stat main -- llfile`.
- [ ] Progress log below updated, including any new bugs found.

---

## 6. Later phases – outline

### Phase 2 – bug fixes (optional, before refactor)
One commit per item from `code-analysis.md` (open items include: command injection in llexec,
`llsize` `ProcessEntry` dead, llmove.cpp:499 wrong attributes, `-o` sequential-if in copy/move,
`llfind -E=s` total, `llcmp -t` trailing content, llprintf `\g`/`%o`/precision,
`FileTimeDifference` signed/unsigned, `RunCommand` timeout, `RedirectOutput` tee no-op,
unchecked `strcpy` in llfile.cpp, `Handle::IsValid` vs NULL, `SharePtr::Clear` leak).
Each fix re-blesses only the golden cases it intentionally changes.

### Phase 3 – type aliases (`llfile/llplatform.h`)
Pure renames, no behavior change:
```cpp
#ifdef _WIN32
  #define HAVE_WIN
  #define byte win_byte_override
  #include <windows.h>
  #undef byte
  using LLFindData = WIN32_FIND_DATA;
  using LLFileTime = FILETIME;
  using LLAttr     = DWORD;
  using LLColor    = WORD;
  using LLHandle   = HANDLE;
#else
  // Phase 7: struct LLFindData with the SAME field names (cFileName, dwFileAttributes,
  // ftCreationTime, ftLastAccessTime, ftLastWriteTime, nFileSizeHigh, nFileSizeLow),
  // FILETIME kept as 100ns-since-1601 so all time logic is unchanged.
#endif
```
Replace the 25 direct `<windows.h>` includes with `llplatform.h`; replace type uses throughout.

### Phase 4 – separators
Per the table in §2. Add `LLPath::IsSlash(char)`, `LLPath::AllFilesPattern()` (`"*"` appended
with the right slash), use `LLPath::Join()` instead of `sprintf("%s\\%s")` (llcmp has 6+).

### Phase 5 – MSVC-isms
`sprintf_s`→`snprintf`, `strcpy_s`/`strcat` into fixed buffers → `std::string`,
`_stricmp`/`_strnicmp` → `LLStr::ICompare` wrappers, `ARRAYSIZE` → `std::size`,
`_splitpath` → `LLPath` helpers, `#pragma warning` → guarded by `_MSC_VER`.

### Phase 6 – helper classes (Windows implementation first)
`llfile/platform/`: each wraps today's Win32 call 1:1 on Windows.

| Helper | Wraps (Windows) | Future POSIX |
|---|---|---|
| `LLDirIter` (DirectoryScan backend) | `FindFirstFile`/`FindNextFile`, `GetFullPathName`, `GetFileInformationByHandle` | `opendir`/`readdir`/`lstat`, `realpath`, `st_dev`+`st_ino` |
| `LLFs` | `CreateFile`/`ReadFile`/`WriteFile`/`CloseHandle`, `MoveFileEx`, `DeleteFile`, `RemoveDirectory`, `CreateDirectory`, `SetFileTime`, `CopyFileEx`, `Get/SetFileAttributes`, hard/sym links | `open`/`read`/`write`/`close`, `rename`, `unlink`, `rmdir`, `mkdir`, `utimensat`, copy loop, `chmod`, `link`/`symlink` |
| `LLTime` | `FILETIME`/`SYSTEMTIME` conversions, local/UTC | timespec ↔ FILETIME, `localtime_r`; birthtime via `st_birthtimespec`/`statx` |
| `LLConsole` | `SetConsoleTextAttribute`, `GetConsoleScreenBufferInfo`, `_getch`/`_kbhit` | ANSI escapes from the same `LLColor` bits, `ioctl(TIOCGWINSZ)`, termios |
| `LLError` | `GetLastError`, `FormatMessage` | `errno`, `strerror`, map `ENOENT`↔`ERROR_PATH_NOT_FOUND` etc. |
| `LLProcess` | `CreateProcess`, `WaitForSingleObject`, `RunCommands` | `posix_spawn`, `waitpid` + timeout |
| `MemMapFile` / `Handle` | `CreateFileMapping`/`MapViewOfFile` | `mmap`, fd |
| `LLTrash` | `SHFileOperation(FO_DELETE, FOF_ALLOWUNDO)` | `~/.Trash`, freedesktop Trash |

Migrate one command at a time; run golden + unit tests after each.

### Phase 7 – macOS / Linux
Write the `#else` halves, add build (CMake, or Makefile + `build.csh` + Xcode project to match
sibling tools), Unix fixture script + golden runner variant (expected outputs will differ from
Windows in path separators/attributes – keep a separate `expected-posix/` set), add
`macos-latest`/`ubuntu-latest` jobs to `test.yml`. Decide case-sensitivity policy
(insensitive on Windows/macOS, sensitive on Linux, flag to override). Handle alias collisions.

Attribute mapping on POSIX: read-only ⇐ no write permission; hidden ⇐ leading `.`
(+ `UF_HIDDEN` on macOS); reparse point ⇐ `S_ISLNK` (use `lstat`); device ⇐ `S_ISCHR`/`S_ISBLK`;
system/archive/compressed/encrypted ⇐ never set. Document this in the help text.

### Phase 8 – optional Unix features
Watch (inotify / FSEvents), trash, xattr-as-streams, disk list for `llsize`, owner/group display.

---

## 7. Known bugs to watch for while writing tests

From `code-analysis.md` (still open when this plan was written) – expect tests in these areas to
capture odd behavior; mark unit tests `may_fail` as described in §5.6:

- `llsize` with file/dir args does nothing (`ProcessEntry` returns `sIgnore`).
- `llcopy`/`llmove` `-o` alone never overwrites.
- `llfind -E=s` reports last file size, 32-bit.
- `llcmp -t` treats extra trailing content as equal.
- `llprintf`: `\g` prints `<`, `%o` prints hex, precision ignored.
- `FileTimeDifference` sign error when dst is older.
- `-3=<file>` tee mode does nothing.

---

## 8. Progress log

| Date | Phase | Who/where | Notes |
|---|---|---|---|
| 2026-12-14 | plan | macOS | Plan written; no code changes yet. |
| 2026-12-17 | 1 (golden) | Windows 11, en-US, EST | Golden harness done on branch `multi-os/phase1-tests`. **Layout changed:** `testing/` instead of `tests/`, results per platform in `testing/<platform>/results/` (Windows blessed in `testing/windows/results/`, macOS later in `testing/macos/results/`). 351 cases, blessed, two consecutive compare runs 351/351 clean. `.github/workflows/test.yml` added (not yet run on GitHub). No product code changed. **Still open in Phase 1:** doctest unit-test project (§5.6); CI green on GitHub. See `testing/README.md`. |

| 2026-12-18 | 2 (bug fixes) | Windows 11, en-US, EST | Branch `multi-os/phase2-5` (from `multi-os/phase1-tests`), one commit per fix, 25 fixes; each re-blessed only the cases it intentionally changed (listed in its commit message). 356 cases, full run clean. Fixed: copy/move `-o`, `-cr`/`-cw`, move attributes and `-L` 183, del never removes the cwd, `#b` crash, `ld -R`, `-I` subdir entries, prompts with non-console stdin (the `lc -O` hang), llprintf width/precision/`%o`/`\g`, `llfind -E=s`, `llcmp -t` trailing + duplicate output, `FileTimeDifference`, exec timeout, `GetErrorMsg`, `-3` tee, install long path, `Handle::IsValid`, `SharePtr::Clear`, `RemoveFile`, llstring pad bounds + ctype casts, llinfo mapping/PE bounds, DST-aware time display (fixture changed to match, goldens unchanged), llexec quoting of paths with `& \| < > ^`. Harness: tree reads metadata per item (`Refresh()`), `{EXECOPY}` token. See "Still open after Phase 2" below. |

| 2026-12-18 | 3 (type aliases) | Windows 11, en-US, EST | `llfile/llplatform.h` added: single `<windows.h>` include (byte workaround), `HAVE_WIN`, `LLFindData`/`LLFileTime`/`LLHandle`/`LLAttr`/`LLColor`. All 25 direct includes replaced; `WIN32_FIND_DATA`/`FILETIME`/`HANDLE` renamed throughout. **Deviation:** `DWORD`/`WORD` not renamed (they mean attributes, error codes, sizes...; retype them with the Phase 6 helper APIs). `Compress/` (minilzo) untouched. Golden 356/356 byte-identical. |
| 2026-12-18 | 4 (separators) | Windows 11, en-US, EST | `LL_DIR_CHR`/`LL_DIR_SLASH` in llplatform.h; `LLPath::IsSlash`, `FindLastDirChr`, `JoinBuf`. Path joins and slash tests in dirscan, llcmp (10 joins), llcopy, lldir, llprintf, llsupport, lldel converted. Windows-only literals (`\\?\`, `\\.\PhysicalDrive`, WMI, version resources, FileSectors), escapes, help text untouched. Golden byte-identical. Found while doing it: `RemoveLastSlash` left an embedded NUL, so lldel printed `rmdir dir1\0`; fixed in its own commit, 8 `del-*` cases re-blessed. |
| 2026-12-18 | 5 (MSVC-isms) | Windows 11, en-US, EST | Portable helpers in llplatform.h: `LLStrCopy`/`LLStrCat` (bounded, truncate), `LLStrICmp`/`LLStrNICmp`, `LLStrLower`/`LLStrUpper`, `LLStrError`, `LLFOpen`, `LLGetEnv`, `LLLocalTime`/`LLGmTime` (POSIX `_r` argument order). Replaced: `ARRAYSIZE`→`std::size` (86), `strcpy_s`/`strcat_s`/`strncpy_s` (32), `_stricmp`/`_strnicmp` (28), `sprintf_s`/`_snprintf`→`snprintf` (14), `fopen_s`, `strerror_s`, `_strlwr_s`/`_strupr_s`, `_dupenv_s`, `localtime_s`/`gmtime_s`, `_splitpath` → `LLPath::GetDirectory` (also keeps the drive now). `#pragma warning` guarded by `_MSC_VER`. `getopt.cpp`/`LocaleFmt.cpp` were compiled but unused: removed from the project (files kept); their globals would clash with libc on POSIX. **Deviation:** fixed buffers became bounded C-string helpers, not `std::string` (most feed Win32 APIs; convert with the Phase 6 helpers). **Left for Phase 6** (Win32-only or need the helper classes): `_access`, `_fileno`/`_setmode`/`_isatty`, `_dup2`, `_getch`/`_getche`, `_mktemp_s`, `mbstowcs_s` (dirscan wide fallback), `ctime_s` (llinfo PE), `wmemory.h` `memcpy_s`/`memmove_s`, `MAX_PATH`/`_MAX_*`. |

| 2026-12-18 | 6 (helpers) | Windows 11, en-US, EST | Branch `multi-os/phase6`. `llfile/platform/` added, each a 1:1 Win32 wrapper with `#ifdef HAVE_WIN` bodies ready for a POSIX half: **LLError** (`LLErr`, `Last/SetLast`, `Message`, `LLErr*` codes), **LLTime** (`LLSysTime`, `NowUtc`, `To/FromSystemTime`, DST-aware `ToLocalSystemTime`, `Compare`, `FromUnix` (64-bit now), `Ticks`, `TickMsec`, `SleepMsec`), **LLConsole** (`IsConsole`, colors, `Width`, `GetCursorX`, `WriteInPlace`, keys, `Beep`, `SetBinary`), **LLProcess** (`Start/Wait/ExitCode/Kill`; `RunCommand` + `RunCommands` use it), **LLTrash** (`Move`), **LLFs** (attributes, `FullPath`, cwd, `MakeDir`, `Move`, `Delete`, `GetFileInfo`/`LLFileInfo`, `SetModTime`, `Copy` with portable `LLProgressCb`, and class **LLFile** for raw read/write), **LLDirIter** (`First/Next/Close` behind `DirectoryScan`). `MemMapFile` got a portable interface. `FILE_ATTRIBUTE_*` and `MOVEFILE_*` values are kept as the portable bit layout (Phase 7 defines them on POSIX). Bugs fixed on the way (separate commits or noted in the commit): `CopyFollowFile` with stdin source always failed; `Handle` closed stdout/stdin after `AppendFile`/`CopyFollowFile` to `-`; `m_maxATime` low word never initialized. A signed `LLTime::Compare` regression was caught by `dir-*ctime*` and fixed. Golden 356/356. **Left for Phase 7** (Windows-only features to guard or port): lldir reparse/hard-link/owner listing (`DeviceIoControl`, `OpenFileById`, `GetFileInformationByHandleEx`, `Handle`), `Security.cpp`, `llsize` disks (WMI), `llinfo` PE/version/ADS/signature, `FileSectors`, `SearchPath` in `RunExtension`, `GetTempFileNameA` (secure delete), llreplace temp file (`_mktemp_s`, `_SH_DENYNO`), `_doserrno`, `_stat`, `OutputDebugString`, `DWORD`/`WORD` retyping. |
| 2026-12-30 | 7a (macOS build) | macOS (Apple silicon), Xcode | Branch `multi-os/phase7` (stacked on `multi-os/phase6`). **Decisions:** Xcode project `llfile.xcodeproj` (ad-hoc signed, C++20, macOS 15) plus `build.csh [release\|debug] [direct] [clean]`; `direct` compiles with `c++` into `build/<cfg>/` and is the Linux default. On Unix, install creates only the `ll*` names (new aliases `llwhere`, `llprintf`, `llinfo`). Unsupported features print `<feature> is not supported on macOS` (`LLMsg::NotSupported`) and count as an error. **POSIX halves** for every `platform/` helper: errno-based `LLErr`, `clock_gettime`/`timegm` time, ANSI colors (tty only), termios keys, `posix_spawn` of `/bin/sh -c`, `~/.Trash` (macOS) or the XDG trash (Linux), stat/lstat attribute mapping (dir, symlink→REPARSE_POINT, no owner write→READONLY, leading `.` or `UF_HIDDEN`→HIDDEN), `opendir`+`fnmatch` (case-insensitive on macOS), `mmap` MemMapFile. New on both platforms: `LLFs::Chmod`, `LLFs::TempFileName`, `LLFile::eWriteCreate`, `LLMakeTempName`, `LL_SH_DENYNO`, `LL_PATH_SEP`, `LLCPPLIB` (version shows `libc++_N`). Windows-only and guarded: `-W` watch, ADS, `llinfo` PE/version/signature (only `-S` works), `TakeOwnership`/privileges, WMI disks (`llsize` lists mounts instead), PATH extension search in `RunExtension`. CI: `build-macos` job (Xcode build, `build.csh direct`, smoke run that fails only on a crash, exit >= 128). Every Windows path is unchanged or calls a wrapper that runs the same Win32 call; **Windows golden 356/356 still to confirm in CI.** **Open (7b+):** `llexec` templates need POSIX shell quoting (`/bin/sh` expands `*`); `llsize` lists pseudo file systems; Linux branches never compiled; golden runner's version regex expects `C++_\d+` (7c); `-W` exit code. **Pre-existing bugs found (unchanged):** `llcopy -z` never truncates an existing destination; LZO output has no block lengths, so decompressing files > 4 KB is misaligned; compress divides by `readCnt` (crash on an empty file). Compress source now opens share-all on Windows (was share 0). |
| 2026-12-30 | 1 (unit tests) | macOS (Apple silicon) | Phase 1 leftover done: doctest unit tests in `testing/unit` (layout as in golden: `testing/`, not `tests/`). 57 cases / 300 assertions over the §5.6 targets that exist (`LocaleFmt` is no longer compiled; `SharePtr`/`hash` skipped). macOS `./build.csh test` 57/57 (release and debug). Windows `llfile-ms/llfile-tests.vcxproj` (x64, kept out of `llfile.sln`) and CI jobs `unit-windows` + `build-macos` (`build.csh test`); **not yet built on Windows**. Known bugs as `may_fail`: `IsSameFile` true for two missing files (both id -1), `CreateDirectories` false after creating one directory, `#c` with a directory capitalizes the separator. Also fixed: llfile.cpp `_DEBUG` CRT-debug block guarded with `HAVE_WIN` (debug builds failed on macOS). |

### Findings while writing Phase 1 tests (most fixed in Phase 2, see log)

New:
- **File times shown with the current UTC offset, not the historical one.** `FileTimeToLocalFileTime`
  (lldir.cpp:329, llfind.cpp:343, llreplace.cpp:757, llsupport.cpp:891) applies today's DST bias, so
  a summer file shows 1 h off in winter, and the display changes with the season. (llinfo.cpp:372 uses
  `SystemTimeToTzSpecificLocalTime` correctly.) The fixture works around it: see `testing/README.md`.
- **`ld -I=<list>`: entries in subdirectories show size 0 and the current time** (`dir1\h.cpp`);
  entries in the cwd are correct. Cases `dir-input-list*`, `dir-stdin-list`.
- **`ld -R` → "Unknown command:R"**, although the help lists `-r or -R`. Case `dir-recurse-R`.
- **`lc -O src readonly-dst` (no `-f`) hangs** waiting for a prompt even with stdin closed and no
  console. Case `copy-readonly-dst` (5 s timeout, recorded as `exit=TIMEOUT`).
- **`lm -L` reports error 183 after successfully creating the hard link** (exit 1). Case `move-hardlink-L`.
- **`lm -cr` prints a spurious "ignore overwrite" warning** after a successful move. Case `move-dst-make-readonly`.

Confirmed from §7: `-3` tee writes the file but nothing to stdout (`dir-tee-out`); `llprintf` `\g`
prints `<` and precision is ignored (`printf-escapes`, `printf-precision`); `llcmp -t` treats extra
trailing content as equal (`cmp-text-trailing`); `-o` alone never overwrites (`copy-older-o-dst-older`);
`llsize` ignores file args (`size-file-arg`).

### Still open after Phase 2 (decisions for the owner)

- **lldel schedules delete-on-reboot** (`MoveFileEx(..., MOVEFILE_DELAY_UNTIL_REBOOT)`) automatically
  when a directory can't be removed because it's in use. Surprising for a CLI; consider making it opt-in.
- **`llexec` `*`/`#` template substitution** still inserts paths unquoted; only appended paths are
  auto-quoted. Users must quote in the `-c` template.
- **`llsize` ignores file arguments** (design: it reports disks/dirs).
- **`llinfo -G=<pat>`** doesn't seem to filter output; not investigated.
- **`lr -r *.log`** attempts `rmdir` on every directory it visits; possibly intended.
- `LLPath::RemoveLastSlash` writes `'\0'` into a `std::string` without shrinking it (Phase 4).
- `_splitpath` in install drops the drive from `dir` (Phase 5).
- `llprintf -Q` counter, sizes > 4 GB in a few 32-bit fields; `llcmp` bypasses `FilterDir` (refactor).
- llinfo `PrintVersionStrings` returns true for files with a translation table even when no string
  value is found; kept, since it decides which files are listed.
