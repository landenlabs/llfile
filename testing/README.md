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
* **Timestamps:** llfile converts UTC to local time with `FileTimeToLocalFileTime`, which applies the
  *current* UTC offset rather than the one in effect on the file's date. The fixture therefore stores
  `UTC = fixed wall time - current offset`, and llfile always shows the same wall-clock values in any
  timezone and season. `.tree` files use the same arithmetic. (If DST switches *during* a run,
  re-run.)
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
