# llfile tests

Golden-output (characterization) tests: they record what llfile does **today**, bugs included,
so later refactoring (see `../multi-os-plan.md`) can prove it changed nothing.

```
testing/
  cases.json               test cases (shared by all platforms)
  run-golden.ps1           runner: compare (default) or -Update to re-bless
  fixture/make-fixture.ps1 deterministic test tree (also New-LLFixture / Get-LLTree / Remove-LLFixture)
  windows/results/         blessed Windows results: <case>.out, <case>.tree, _run.txt
  macos/results/           (later) same cases on macOS
```

## Run

```powershell
build.bat nodist                                     # build Release llfile.exe
powershell -ExecutionPolicy Bypass -File testing\run-golden.ps1                 # compare all
powershell -ExecutionPolicy Bypass -File testing\run-golden.ps1 -Filter cmp-*   # subset
```

Options: `-Exe <path>` (default: newest `llfile-ms\**\Release\llfile.exe`), `-Filter <wildcard>`,
`-Update`, `-KeepTemp` (keep fixtures under `%TEMP%\llfile-golden`), `-Platform <name>` (results dir),
`-TimeoutSec <n>`.

Exit code = number of failing cases. On a mismatch a `git diff` is printed and the actual output is
left in `%TEMP%\llfile-golden\_actual\`. `windows\results\_run.txt` is a report of the last full
run (environment + outcome); it is not compared.

## Update (re-bless)

Only after an **intentional** behavior change:

```powershell
powershell -ExecutionPolicy Bypass -File testing\run-golden.ps1 -Update -Filter <changed cases>
git diff testing/windows/results        # review every changed line before committing
```

Then run the full compare twice; both must be clean.

## Add a case

Append to `cases.json`:

```json
{ "name": "dir-sort-size", "cmd": "-xd", "args": ["-~", "-S=s"], "cwd": ".", "mutates": false }
```

| Field | Meaning |
|---|---|
| `name` | unique, case-insensitively (it is a file name) |
| `cmd` | `-x<c>` command selector; must be argv[1] (`llfile.cpp:319` requires it) |
| `args` | argument list; `{ROOT}` = absolute fixture root, `{EXE}` = llfile.exe path, `{EXECOPY}` = copy of the exe at `bin\llfile.exe` in the fixture |
| `cwd` | working dir relative to the fixture root (default `.`) |
| `stdin` | text fed to stdin (default: stdin closed, so prompts cannot hang) |
| `env` | extra environment variables (`{ROOT}` allowed). Always set: `LLTEST_VAR`, `LLTEST_LIST`, `LLTEST_DIRS` |
| `mutates` | also snapshot the tree after the run into `<case>.tree` |
| `skipIf` | `["noJunction"]`, `["noHardlink"]`, `["noSymlink"]` - skip if the fixture couldn't create it |
| `compare` | `full` (default) or `smoke` (only records whether stdout/stderr were non-empty) |
| `timeoutSec` | per-case timeout (default 30) |
| `note` | free text |

Use **relative paths** in args, and `-~` (absolute dates) for dir listings - the default relative
age ("6.1 years") changes over time.

## How determinism is achieved

* **Fresh fixture per case**, so cases can't affect each other.
* **Timestamps:** the fixture stamps fixed local wall-clock times (09:00-17:00, converted to UTC with
  the time zone rules for each date, so DST aware). llfile displays local time the same way, so it
  shows the same values in any timezone and season. `.tree` files use .NET's local `LastWriteTime`.
* **No console:** llfile runs with `CreateNoWindow`, the same locally and on CI. Console-only output
  (copy progress via `WriteConsoleA`, colors) is therefore not captured.
* **stdout and stderr are captured separately** (their interleaving isn't stable) and read as
  Latin-1 so bytes round-trip exactly.
* **Locale:** number/date formatting follows the user locale. The results were blessed with
  `en-US`; another locale will show different separators/date order (`_run.txt` records it).

Normalizations (`Normalize-Output` in `run-golden.ps1`, each commented with its source line):
CRLF to LF, fixture root to `<ROOT>`, exe path to `<EXE>`, version banner to `<VERSION>`,
elapsed time to `<TIME>`, relative age to `<AGE>`, dates from 2025 on (i.e. "now") to `<NOW>`, and
the copy/move summary line is dropped (it only prints when the run took more than 500 ms).

## Coverage

351 cases: help for every command, general errors, and dir (sort keys, filters, attributes, time
display/tests, size ops, regex, depth, input lists, stdin, redirect/tee, attribute changes), find,
where, cmp, grep and replace (inline, backup, regex groups, match file), printf, copy, move, del,
exec, info, size (smoke). Not covered: `-W` watch, install/uninstall, recycle bin, delete-on-reboot,
interactive prompts, anything needing admin.

## Unit tests (`testing/unit`, doctest)

The golden cases above test the program from outside. The unit tests call the helpers directly:
`LLPath`, `PatternMatch`/`WildCompare`, llstring, `LLSup` parsing (size, time, list, attributes,
numbers), the `#`/`*` destination rename tokens, and, in a temp directory, `LLFs`, `LLFile`,
`LLDirIter`, `DirectoryScan` file ids, `MemMapFile`, `CreateDirectories`, `RemoveFile` and
`SetFileModTime`. They are built from every llfile source except `llfile.cpp` (which has `main`),
and `doctest.h` 2.4.11 is vendored.

| Platform | Build and run |
|---|---|
| macOS / Linux | `./build.csh test` (or `./build.csh debug test`) → `build/<config>/llfile-tests` |
| Windows | `msbuild llfile-ms\llfile-tests.vcxproj /p:Configuration=Release /p:Platform=x64`, then `llfile-ms\Bin\x64\Release\llfile-tests.exe` |

`llfile-tests.vcxproj` is not in `llfile.sln`, so it can't break the main build; keep its source
list in sync with `llfile.vcxproj`. Pass doctest options such as `-tc="*Pattern*"` or `-s` to the
exe (on Unix: `setenv LLTEST_ARGS "-s"`).

The tests record current behavior. A known bug gets a test that states the correct behavior,
marked `* doctest::may_fail()`; it reports as an error but doesn't fail the run. Fix the bug and
remove the marker. Open ones: `IsSameFile` is true for two missing files, `CreateDirectories`
returns false after creating a single directory, and `#c` doesn't capitalize a name that has a
directory in front.
