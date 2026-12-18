<#
.SYNOPSIS
  Golden-output (characterization) tests for llfile.

.DESCRIPTION
  For every case in cases.json:
    1. build a fresh deterministic fixture (fixture\make-fixture.ps1) under $env:TEMP\llfile-golden
    2. run   llfile.exe <cmd> <args...>   in <fixture>\<cwd>, stdin closed (or fed from the case)
    3. capture exit code, stdout and stderr (separately - their relative order is not stable)
    4. normalize (see Normalize-Output; every rule names the source line that needs it)
    5. compare to <Platform>\results\<case>.out (+ .tree for mutating cases)

  -Update writes the results instead of comparing (initial bless, or an intentional change).

.EXAMPLE
  .\run-golden.ps1                   # compare all
  .\run-golden.ps1 -Filter dir-*     # subset
  .\run-golden.ps1 -Update           # re-bless
#>
param(
    [string]$Exe,
    [string]$Filter = '*',
    [switch]$Update,
    [switch]$KeepTemp,
    [string]$Platform = 'windows',
    [string]$Cases = (Join-Path $PSScriptRoot 'cases.json'),
    [int]$TimeoutSec = 30
)

Set-StrictMode -Version 2
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'fixture\make-fixture.ps1')

$repo    = Split-Path $PSScriptRoot -Parent
$results = Join-Path $PSScriptRoot "$Platform\results"
$latin1  = [Text.Encoding]::GetEncoding(28591)   # byte <-> char 1:1, keeps output byte-exact

if (-not $Exe) {
    # Same lookup as build.bat: newest llfile.exe under llfile-ms in a ...\Release directory
    $Exe = Get-ChildItem (Join-Path $repo 'llfile-ms') -Recurse -Filter 'llfile.exe' |
        Where-Object { $_.DirectoryName -match '\\Release$' } |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $Exe -or -not (Test-Path -LiteralPath $Exe)) { throw "llfile.exe not found (use -Exe)" }

$tempBase = Join-Path ([Environment]::GetEnvironmentVariable('TEMP')) 'llfile-golden'
$actualDir = Join-Path $tempBase '_actual'
New-Item -ItemType Directory -Force $tempBase, $actualDir, $results | Out-Null

# ---------------------------------------------------------------------------------------------
# Windows command-line quoting (MSVC CRT / CommandLineToArgvW rules)
function ConvertTo-ArgString([string]$a) {
    if ($a -eq '') { return '""' }
    if ($a -notmatch '[\s"]') { return $a }
    $sb = New-Object Text.StringBuilder
    [void]$sb.Append('"')
    $bs = 0
    foreach ($ch in $a.ToCharArray()) {
        if ($ch -eq '\') { $bs++; continue }
        if ($ch -eq '"') { [void]$sb.Append('\', 2 * $bs + 1); $bs = 0; [void]$sb.Append('"'); continue }
        if ($bs) { [void]$sb.Append('\', $bs); $bs = 0 }
        [void]$sb.Append($ch)
    }
    if ($bs) { [void]$sb.Append('\', 2 * $bs) }
    [void]$sb.Append('"')
    return $sb.ToString()
}

# ---------------------------------------------------------------------------------------------
# Normalization. Keep this list short and explicit - over-normalizing hides regressions.
function Normalize-Output([string]$text, [string[]]$roots) {
    # Line endings -> \n
    $text = $text -replace "`r`n", "`n"

    # Path of the llfile.exe under test (cases may pass it via {EXE}) -> <EXE>
    $text = [regex]::Replace($text, [regex]::Escape($Exe), '<EXE>', 'IgnoreCase')

    # Absolute fixture root (long + 8.3 short form, both slash styles) -> <ROOT>
    foreach ($r in $roots) {
        foreach ($form in @($r, ($r -replace '\\', '/'))) {
            $text = [regex]::Replace($text, [regex]::Escape($form), '<ROOT>', 'IgnoreCase')
        }
    }

    # Version banner from every sHelp / header, e.g. "v6.12.10(x64)c8  C++_650 Dec 17 2026"
    # (llfile.cpp / llbase.cpp version macro + __DATE__ + _MSC_VER)
    $text = [regex]::Replace($text, 'v\d+\.\d+\.\d+\(\w+\)\S*\s+C\+\+_\d+\s+\w{3}\s+\d{1,2}\s+\d{4}', '<VERSION>')

    # llinfo on the exe under test: PE link timestamp and version resource change on every build
    $text = [regex]::Replace($text, '(?m)^(\s*Compiled: ).*$', '$1<COMPILED>')
    $text = [regex]::Replace($text, '(?m)^(\s*(File|Product)Version: )\d+(\.\d+)+', '$1<VERSION>')

    # Copy/move summary is printed only when the run took > 500 ms (llcopy.cpp:261, llmove.cpp:248),
    # so the whole line is timing-dependent: drop it.
    $text = [regex]::Replace($text, '(?m)^[\d.]+ \((seconds|minutes|hours)\), \d+\(Files\), .*\(MB/sec\)\n', '')

    # Remaining elapsed time (LLMsg::PresentMseconds, llmsg.cpp:207; used by llexec.cpp:275,
    # llinfo.cpp:599, llsize.cpp:814)
    $text = [regex]::Replace($text, '\d+(\.\d+)? \((seconds|minutes|hours)\)', '<TIME>')

    # Fixture timestamps are all 2020-2024. A displayed date from 2025 on is "now" - e.g. ld -I=<list>
    # shows the current time (and size 0) for entries in subdirectories (see Progress log).
    $text = [regex]::Replace($text, '\b\d\d/\d\d/20(2[5-9]|[3-9]\d) \d\d:\d\d [AP]M\b', '<NOW>')

    # Relative file age "   6.1 years " (lldir.cpp:312, llfind.cpp:428) depends on 'now'.
    # Most cases use -~ (absolute dates) so this only affects the dedicated relative-age cases.
    $text = [regex]::Replace($text, ' *-?\d+\.\d (years|days |hours|mins |secs ) ', '<AGE> ')

    return $text
}

function Format-Result($case, [string]$cmdLine, $exitCode, [string]$stdout, [string]$stderr) {
    $sb = New-Object Text.StringBuilder
    [void]$sb.Append("# case: $($case.name)`n")
    [void]$sb.Append("# run:  llfile $cmdLine`n")
    [void]$sb.Append("# cwd:  $(Get-Prop $case 'cwd' '.')`n")
    [void]$sb.Append("exit=$exitCode`n")
    [void]$sb.Append("--- stdout`n")
    [void]$sb.Append($stdout)
    if ($stdout -and -not $stdout.EndsWith("`n")) { [void]$sb.Append("`n<no newline at end>`n") }
    [void]$sb.Append("--- stderr`n")
    [void]$sb.Append($stderr)
    if ($stderr -and -not $stderr.EndsWith("`n")) { [void]$sb.Append("`n<no newline at end>`n") }
    return $sb.ToString()
}

function Get-Prop($obj, [string]$name, $default) {
    if ($obj.PSObject.Properties[$name] -and $null -ne $obj.$name) { return $obj.$name }
    return $default
}

# ---------------------------------------------------------------------------------------------
function Invoke-Case($case) {
    $name = $case.name
    $work = Join-Path $tempBase $name
    Remove-LLFixture $work
    $fx = Join-Path $work 'fx'
    $caps = New-LLFixture -Root $fx
    $fxLong  = [LLFixture.Native]::LongPath($fx)
    $fxShort = [LLFixture.Native]::ShortPath($fx)
    # Also $fx as built from %TEMP%, which may mix forms (e.g. C:\Users\RUNNER~1\...\llfile-golden\...)
    $roots = @($fxLong, $fxShort, $fx) | Select-Object -Unique | Sort-Object Length -Descending

    $skipIf = Get-Prop $case 'skipIf' $null
    if ($skipIf) {
        foreach ($need in @($skipIf)) {
            if ($need -match '^no(\w+)$' -and $caps.ContainsKey($Matches[1].ToLower()) -and -not $caps[$Matches[1].ToLower()]) {
                return @{ status = 'skip'; reason = $need }
            }
        }
    }

    $cwd = Join-Path $fx (Get-Prop $case 'cwd' '.')
    # {EXECOPY}: copy the exe under test into <fixture>\bin so the run doesn't depend on what else
    # sits next to the real exe (llinfo's exit code counts matching files).
    if ((@(Get-Prop $case 'args' @()) -join ' ') -like '*{EXECOPY}*') {
        New-Item -ItemType Directory -Force (Join-Path $fx 'bin') | Out-Null
        Copy-Item -LiteralPath $Exe -Destination (Join-Path $fx 'bin\llfile.exe')
    }
    $argList = @($case.cmd) + @(Get-Prop $case 'args' @()) | ForEach-Object { $_.Replace('{ROOT}', $fxLong).Replace('{EXECOPY}', 'bin\llfile.exe').Replace('{EXE}', $Exe) }
    $cmdLine = ($argList | ForEach-Object { ConvertTo-ArgString $_ }) -join ' '
    $shownCmd = ((@($case.cmd) + @(Get-Prop $case 'args' @())) | ForEach-Object { ConvertTo-ArgString $_ }) -join ' '

    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = $Exe
    $psi.Arguments = $cmdLine
    $psi.WorkingDirectory = $cwd
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true            # no console: same behaviour locally and on CI
    $psi.RedirectStandardInput = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.StandardOutputEncoding = $latin1
    $psi.StandardErrorEncoding = $latin1
    $psi.EnvironmentVariables['LLTEST_VAR'] = 'golden-value'
    $psi.EnvironmentVariables['LLTEST_LIST'] = 'one;two;three'
    $psi.EnvironmentVariables['LLTEST_DIRS'] = "$fxLong\dir1;$fxLong\dir2"
    $envAdd = Get-Prop $case 'env' $null
    if ($envAdd) { foreach ($p in $envAdd.PSObject.Properties) { $psi.EnvironmentVariables[$p.Name] = ($p.Value -replace '\{ROOT\}', $fxLong) } }

    # .NET Framework's stdin StreamWriter uses Console.InputEncoding and would emit a UTF-8 BOM;
    # Latin-1 has no preamble, so stdin bytes arrive exactly as given.
    try { [Console]::InputEncoding = $latin1 } catch { }
    $p = [Diagnostics.Process]::Start($psi)
    $outTask = $p.StandardOutput.ReadToEndAsync()
    $errTask = $p.StandardError.ReadToEndAsync()
    $stdin = Get-Prop $case 'stdin' $null
    if ($null -ne $stdin) {
        $bytes = $latin1.GetBytes(($stdin -replace '\{ROOT\}', $fxLong))
        $p.StandardInput.BaseStream.Write($bytes, 0, $bytes.Length)
    }
    $p.StandardInput.Close()
    if (-not $p.WaitForExit([int](Get-Prop $case 'timeoutSec' $TimeoutSec) * 1000)) {
        try { $p.Kill() } catch { }
        $exitCode = 'TIMEOUT'
    } else {
        $p.WaitForExit()
        $exitCode = $p.ExitCode
    }
    $stdout = Normalize-Output $outTask.Result $roots
    $stderr = Normalize-Output $errTask.Result $roots

    $compare = Get-Prop $case 'compare' 'full'
    if ($compare -eq 'smoke') {
        # Machine-dependent output (e.g. llsize): only record that something was printed
        $stdout = if ($stdout.Trim()) { "<non-empty, not compared>`n" } else { "" }
        $stderr = if ($stderr.Trim()) { "<non-empty, not compared>`n" } else { "" }
    }
    $outText = Format-Result $case $shownCmd $exitCode $stdout $stderr

    $treeText = $null
    if (Get-Prop $case 'mutates' $false) {
        $treeText = ((Get-LLTree $fx) -join "`n") + "`n"
        $treeText = Normalize-Output $treeText $roots
        # Fixture times are all 2020-2024; anything later was written by the command just now.
        $treeText = [regex]::Replace($treeText, '\b20(2[5-9]|[3-9]\d)-\d\d-\d\dT\d\d:\d\d:\d\d\b', '<NOW>')
    }

    if (-not $KeepTemp) { Remove-LLFixture $work }
    return @{ status = 'ran'; out = $outText; tree = $treeText }
}

function Write-Latin1([string]$path, [string]$text) { [IO.File]::WriteAllBytes($path, $latin1.GetBytes($text)) }

function Compare-File([string]$expectedPath, [string]$actualText, [string]$actualPath) {
    Write-Latin1 $actualPath $actualText
    if (-not (Test-Path -LiteralPath $expectedPath)) { return "missing expected file $expectedPath" }
    $exp = [IO.File]::ReadAllBytes($expectedPath)
    $act = [IO.File]::ReadAllBytes($actualPath)
    if ([Convert]::ToBase64String($exp) -eq [Convert]::ToBase64String($act)) { return $null }
    $git = Get-Command git -ErrorAction SilentlyContinue
    if ($git) {
        $ErrorActionPreference = 'Continue'
        return (& git --no-pager -c core.autocrlf=false diff --no-index --no-color -U2 -- $expectedPath $actualPath | Out-String)
    }
    return (Compare-Object (Get-Content $expectedPath) (Get-Content $actualPath) | Out-String)
}

# ---------------------------------------------------------------------------------------------
$all = Get-Content -Raw -LiteralPath $Cases | ConvertFrom-Json
$selected = @($all | Where-Object { $_.name -like $Filter })
$names = @{}
foreach ($c in $all) { if ($names.ContainsKey($c.name)) { throw "duplicate case name $($c.name)" }; $names[$c.name] = 1 }

Write-Host "llfile golden tests: $($selected.Count) case(s), exe=$Exe, mode=$(if ($Update) {'UPDATE'} else {'compare'})"
$pass = 0; $fail = 0; $skip = 0; $failed = @(); $skipped = @()
$sw = [Diagnostics.Stopwatch]::StartNew()

foreach ($case in $selected) {
    $r = Invoke-Case $case
    $outPath  = Join-Path $results "$($case.name).out"
    $treePath = Join-Path $results "$($case.name).tree"
    if ($r.status -eq 'skip') {
        $skip++; $skipped += "$($case.name) ($($r.reason))"
        Write-Host ("SKIP {0} ({1})" -f $case.name, $r.reason) -ForegroundColor DarkYellow
        continue
    }
    if ($Update) {
        Write-Latin1 $outPath $r.out
        if ($r.tree) { Write-Latin1 $treePath $r.tree } elseif (Test-Path $treePath) { Remove-Item $treePath }
        $pass++
        continue
    }
    $diffs = @()
    $d = Compare-File $outPath $r.out (Join-Path $actualDir "$($case.name).out")
    if ($d) { $diffs += $d }
    if ($r.tree) {
        $d = Compare-File $treePath $r.tree (Join-Path $actualDir "$($case.name).tree")
        if ($d) { $diffs += $d }
    }
    if ($diffs) {
        $fail++; $failed += $case.name
        Write-Host "FAIL $($case.name)" -ForegroundColor Red
        $diffs | ForEach-Object { Write-Host $_ }
    } else {
        $pass++
    }
}

$sw.Stop()
$summary = "{0}: {1} passed, {2} failed, {3} skipped in {4:n1}s" -f $(if ($Update) {'updated'} else {'compared'}), $pass, $fail, $skip, $sw.Elapsed.TotalSeconds
Write-Host $summary

if ($Filter -eq '*') {
    # Run report (not compared): environment + outcome of the latest full run
    $ErrorActionPreference = 'Continue'
    $ver = (Get-Item $Exe).VersionInfo
    $report = @(
        "llfile golden test run"
        "date:      $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss zzz')"
        "mode:      $(if ($Update) {'update (bless)'} else {'compare'})"
        "exe:       $(if ($Exe.StartsWith($repo, 'OrdinalIgnoreCase')) { $Exe.Substring($repo.Length + 1) } else { 'llfile.exe (copy)' })  ($($ver.FileVersion), $((Get-Item $Exe).LastWriteTime.ToString('yyyy-MM-dd HH:mm')))"
        "git:       $((& git -C $repo rev-parse --short HEAD 2>$null)) $((& git -C $repo rev-parse --abbrev-ref HEAD 2>$null))"
        "os:        $([Environment]::OSVersion.VersionString)"
        "culture:   $((Get-Culture).Name)   timezone: $([TimeZoneInfo]::Local.Id)"
        "powershell $($PSVersionTable.PSVersion)"
        "result:    $summary"
        ""
        "skipped:"
    ) + ($skipped | ForEach-Object { "  $_" }) + @("", "failed:") + ($failed | ForEach-Object { "  $_" })
    Write-Latin1 (Join-Path $results '_run.txt') (($report -join "`n") + "`n")
}

exit $fail
