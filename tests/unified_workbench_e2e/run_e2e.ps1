# AeroStudio Unified Workbench E2E Test Runner Entrypoint (PowerShell 5.1+)
# Supports -Flag, --Flag, and --Flag=Value parameter styles.

$ErrorActionPreference = "Stop"

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$DefaultStudioRoot = (Resolve-Path (Join-Path $ScriptDir "..\..")).Path
$DefaultBuildDir = Join-Path $DefaultStudioRoot "build\Release"
$DefaultE2EBuildDir = Join-Path $DefaultStudioRoot "build_unified_e2e\Release"
function Resolve-DefaultCMakeBinDir([string] $StudioRoot) {
    $cmakeOnPath = Get-Command cmake -ErrorAction SilentlyContinue
    if ($cmakeOnPath) { return (Split-Path -Parent $cmakeOnPath.Source) }
    $cacheFile = Join-Path $StudioRoot "build\CMakeCache.txt"
    if (Test-Path $cacheFile) {
        $m = Get-Content -LiteralPath $cacheFile | Select-String -Pattern '^CMAKE_COMMAND:[^=]+=(.+)$' | Select-Object -First 1
        if ($m -and (Test-Path $m.Matches[0].Groups[1].Value)) {
            return (Split-Path -Parent $m.Matches[0].Groups[1].Value)
        }
    }
    $candidates = @(
        "C:\Program Files\CMake\bin",
        "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin",
        "C:\Program Files\Microsoft Visual Studio\18\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin",
        "C:\Program Files\Microsoft Visual Studio\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin",
        "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin",
        "C:\Program Files\Microsoft Visual Studio\2022\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin",
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
    )
    foreach ($c in $candidates) {
        if (Test-Path (Join-Path $c "cmake.exe")) { return $c }
    }
    return ""
}
$DefaultCMakeBinDir = Resolve-DefaultCMakeBinDir $DefaultStudioRoot

function Show-Usage {
    Write-Host @"
AeroStudio Unified Workbench E2E Test Runner
Usage:
  run_e2e.ps1 [options]

Options (supports both --Flag and -Flag):
  --Milestone <M1..M5|all>         Comma-separated milestones (default: all)
  --Tier <1|2|3|4|all>             Comma-separated tiers (default: all)
  --Ids <id,id,...>                Select exact manifest IDs
  --Filter <pattern>               Filter tests by ID/title/feature/path substring or glob
  --BuildDriver                    Configure & build cpp_driver into build_unified_e2e (Release)
  --ValidateSuite                  Strict manifest schema, unique ID, directory alignment, and fixture check
  --DryRun                         Validate and print planned execution without running tests
  --KeepWorkspacesOnFailure        Preserve isolated temp workspaces when a test fails
  --OutReport <path>               Atomically checkpoint JSON coverage to <path> throughout the run
  --StudioRoot <path>              AeroStudio repository root (default: $DefaultStudioRoot)
  --BuildDir <path>                AeroStudio Release binary directory (default: $DefaultBuildDir)
  --E2EBuildDir <path>             Standalone cpp_driver Release dir (default: $DefaultE2EBuildDir)
  --CMakeBinDir <path>             Directory containing cmake.exe (default: $DefaultCMakeBinDir)
  --Help                           Show this help message
"@
}

$opts = @{
    Milestone               = "all"
    Tier                    = "all"
    Filter                  = ""
    Ids                     = ""
    BuildDriver             = $false
    ValidateSuite           = $false
    DryRun                  = $false
    KeepWorkspacesOnFailure = $false
    ScreenshotOutDir        = ""
    OutReport               = ""
    StudioRoot              = $DefaultStudioRoot
    BuildDir                = $DefaultBuildDir
    E2EBuildDir             = $DefaultE2EBuildDir
    CMakeBinDir             = $DefaultCMakeBinDir
    Help                    = $false
}

$rawArgs = @($args)
$idx = 0
while ($idx -lt $rawArgs.Count) {
    $token = [string]$rawArgs[$idx]
    if (-not $token.StartsWith("-")) {
        [Console]::Error.WriteLine("[E2E ERROR] Unexpected positional argument '$token'. Run with --Help for usage.")
        exit 2
    }

    $trimmed = $token.TrimStart("-")
    $inlineVal = $null
    if ($trimmed -match "^([^=:]+)[=:](.*)$") {
        $keyRaw = $Matches[1]
        $inlineVal = $Matches[2]
    } else {
        $keyRaw = $trimmed
    }

    $keyNorm = $keyRaw.ToLowerInvariant().Replace("-", "").Replace("_", "")

    function Get-FlagValue {
        if ($null -ne $inlineVal) { return $inlineVal }
        if ($script:idx + 1 -ge $rawArgs.Count) {
            [Console]::Error.WriteLine("[E2E ERROR] Missing value for option '$token'.")
            exit 2
        }
        $script:idx++
        $rawVal = $rawArgs[$script:idx]
        if ($rawVal -is [System.Array]) {
            return (($rawVal | ForEach-Object { [string]$_ }) -join ",")
        }
        return [string]$rawVal
    }

    switch ($keyNorm) {
        "milestone"               { $opts.Milestone = Get-FlagValue }
        "tier"                    { $opts.Tier = Get-FlagValue }
        "filter"                  { $opts.Filter = Get-FlagValue }
        "ids"                     { $opts.Ids = Get-FlagValue }
        "screenshotoutdir"        { $opts.ScreenshotOutDir = Get-FlagValue }
        "outreport"               { $opts.OutReport = Get-FlagValue }
        "studioroot"              { $opts.StudioRoot = Get-FlagValue }
        "builddir"                { $opts.BuildDir = Get-FlagValue }
        "e2ebuilddir"             { $opts.E2EBuildDir = Get-FlagValue }
        "cmakebindir"             { $opts.CMakeBinDir = Get-FlagValue }
        "builddriver"             { $opts.BuildDriver = $true }
        "validatesuite"           { $opts.ValidateSuite = $true }
        "dryrun"                  { $opts.DryRun = $true }
        "keepworkspacesonfailure" { $opts.KeepWorkspacesOnFailure = $true }
        "help"                    { $opts.Help = $true }
        "h"                       { $opts.Help = $true }
        default {
            [Console]::Error.WriteLine("[E2E ERROR] Unknown option '$token'. Run with --Help for usage.")
            exit 2
        }
    }
    $idx++
}

if ($opts.Help) {
    Show-Usage
    exit 0
}

$pythonExe = $null
$pythonCmd = Get-Command python -ErrorAction SilentlyContinue
if ($pythonCmd) {
    $pythonExe = $pythonCmd.Source
} else {
    $pyLauncher = Get-Command py -ErrorAction SilentlyContinue
    if ($pyLauncher) {
        $pythonExe = $pyLauncher.Source
    }
}

if (-not $pythonExe) {
    [Console]::Error.WriteLine("[E2E ERROR] Python 3 executable not found on PATH or standard install path.")
    exit 2
}

$runnerScript = Join-Path $ScriptDir "runner\e2e_runner.py"
if (-not (Test-Path $runnerScript)) {
    [Console]::Error.WriteLine("[E2E ERROR] Runner script not found: $runnerScript")
    exit 2
}

$pyArgs = New-Object System.Collections.Generic.List[string]
if ($pythonExe -match "(?i)py(\.exe)?$") {
    $pyArgs.Add("-3")
}
$pyArgs.Add("-u")
$pyArgs.Add($runnerScript)
$pyArgs.Add("--milestone")
$pyArgs.Add($opts.Milestone)
$pyArgs.Add("--tier")
$pyArgs.Add($opts.Tier)
$pyArgs.Add("--studio-root")
$pyArgs.Add($opts.StudioRoot)
$pyArgs.Add("--build-dir")
$pyArgs.Add($opts.BuildDir)
$pyArgs.Add("--e2e-build-dir")
$pyArgs.Add($opts.E2EBuildDir)
$pyArgs.Add("--cmake-bin-dir")
$pyArgs.Add($opts.CMakeBinDir)

if ($opts.BuildDriver) { $pyArgs.Add("--build-driver") }
if ($opts.ValidateSuite) { $pyArgs.Add("--validate-suite") }
if ($opts.DryRun) { $pyArgs.Add("--dry-run") }
if ($opts.KeepWorkspacesOnFailure) { $pyArgs.Add("--keep-workspaces-on-failure") }
if ($opts.Filter -ne "") {
    $pyArgs.Add("--filter")
    $pyArgs.Add($opts.Filter)
}
if ($opts.Ids -ne "") {
    $pyArgs.Add("--ids")
    $pyArgs.Add($opts.Ids)
}
if ($opts.ScreenshotOutDir -ne "") {
    $pyArgs.Add("--screenshot-out-dir")
    $pyArgs.Add($opts.ScreenshotOutDir)
}
if ($opts.OutReport -ne "") {
    $pyArgs.Add("--out-report")
    $pyArgs.Add($opts.OutReport)
}

& $pythonExe @pyArgs
exit $LASTEXITCODE
