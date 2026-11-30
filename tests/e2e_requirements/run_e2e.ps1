# AeroStudio Requirements-Driven E2E Test Runner Entrypoint (PowerShell 5.1+)
# Supports both --Flag and -Flag parameter styles cleanly.

$ErrorActionPreference = "Stop"

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$DefaultStudioRoot = (Resolve-Path (Join-Path $ScriptDir "..\..")).Path
$DefaultBuildDir = Join-Path $DefaultStudioRoot "build\Release"
$DefaultE2EBuildDir = Join-Path $DefaultStudioRoot "build_e2e\Release"
$DefaultCMakeBinDir = "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"

function Show-Usage {
    Write-Host @"
AeroStudio E2E Test Runner
Usage:
  run_e2e.ps1 [options]

Options (supports both --Flag and -Flag):
  --Tier <1|2|3|4|all>             Comma-separated tiers (default: all)
  --Suite <suites|all>             Comma-separated suites: infra,core_ux,authoring_safety,plugins_sandbox,integration,all (default: all)
  --BuildDir <path>                AeroStudio Release binary directory (default: $DefaultBuildDir)
  --StudioRoot <path>              AeroStudio repository root (default: $DefaultStudioRoot)
  --E2EBuildDir <path>             Standalone cpp_driver Release dir (default: $DefaultE2EBuildDir)
  --CMakeBinDir <path>             Directory containing cmake.exe (default: $DefaultCMakeBinDir)
  --BuildDriver                    Configure & build tests/e2e_requirements/cpp_driver into build_e2e (Release)
  --DryRun                         Validate and print planned execution without running tests
  --ValidateSuite                  Strict schema, unique ID, directory alignment, and fixture check
  --Filter <pattern>               Filter tests by ID/title/path substring or glob
  --KeepWorkspacesOnFailure        Preserve isolated temp workspaces when a test fails
  --OutReport <path>               Write structured JSON report to <path>
  --Help                           Show this help message
"@
}

$opts = @{
    Tier                    = "all"
    Suite                   = "all"
    BuildDir                = $DefaultBuildDir
    StudioRoot              = $DefaultStudioRoot
    E2EBuildDir             = $DefaultE2EBuildDir
    CMakeBinDir             = $DefaultCMakeBinDir
    BuildDriver             = $false
    DryRun                  = $false
    ValidateSuite           = $false
    Filter                  = ""
    KeepWorkspacesOnFailure = $false
    OutReport               = ""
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
        "tier"                    { $opts.Tier = Get-FlagValue }
        "suite"                   { $opts.Suite = Get-FlagValue }
        "builddir"                { $opts.BuildDir = Get-FlagValue }
        "studioroot"              { $opts.StudioRoot = Get-FlagValue }
        "e2ebuilddir"             { $opts.E2EBuildDir = Get-FlagValue }
        "cmakebindir"             { $opts.CMakeBinDir = Get-FlagValue }
        "filter"                  { $opts.Filter = Get-FlagValue }
        "outreport"               { $opts.OutReport = Get-FlagValue }
        "builddriver"             { $opts.BuildDriver = $true }
        "dryrun"                  { $opts.DryRun = $true }
        "validatesuite"           { $opts.ValidateSuite = $true }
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

# Locate Python 3 interpreter
$pythonExe = $null
$pythonCmd = Get-Command python -ErrorAction SilentlyContinue
if ($pythonCmd) {
    $pythonExe = $pythonCmd.Source
} elseif (Test-Path "C:\Users\macx\AppData\Local\Programs\Python\Python314\python.exe") {
    $pythonExe = "C:\Users\macx\AppData\Local\Programs\Python\Python314\python.exe"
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
$pyArgs.Add("--tier")
$pyArgs.Add($opts.Tier)
$pyArgs.Add("--suite")
$pyArgs.Add($opts.Suite)
$pyArgs.Add("--build-dir")
$pyArgs.Add($opts.BuildDir)
$pyArgs.Add("--studio-root")
$pyArgs.Add($opts.StudioRoot)
$pyArgs.Add("--e2e-build-dir")
$pyArgs.Add($opts.E2EBuildDir)
$pyArgs.Add("--cmake-bin-dir")
$pyArgs.Add($opts.CMakeBinDir)

if ($opts.BuildDriver) { $pyArgs.Add("--build-driver") }
if ($opts.DryRun) { $pyArgs.Add("--dry-run") }
if ($opts.ValidateSuite) { $pyArgs.Add("--validate-suite") }
if ($opts.KeepWorkspacesOnFailure) { $pyArgs.Add("--keep-workspaces-on-failure") }
if ($opts.Filter -ne "") {
    $pyArgs.Add("--filter")
    $pyArgs.Add($opts.Filter)
}
if ($opts.OutReport -ne "") {
    $pyArgs.Add("--out-report")
    $pyArgs.Add($opts.OutReport)
}

& $pythonExe @pyArgs
exit $LASTEXITCODE
