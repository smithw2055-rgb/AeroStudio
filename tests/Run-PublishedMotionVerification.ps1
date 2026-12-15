[CmdletBinding()]
param(
    [string] $StudioBuild = (Join-Path (Split-Path -Parent $PSScriptRoot) 'build'),
    [string] $OutputRoot = '',
    [ValidateSet('Debug', 'Release', 'RelWithDebInfo', 'MinSizeRel')]
    [string] $Configuration = 'Release',
    [ValidateRange(1, 64)]
    [int] $Parallel = 4,
    [switch] $SkipBuild
)
$ErrorActionPreference = 'Stop'
function CacheValue([string] $Cache,[string] $Key) {
    $value = Get-Content -LiteralPath $Cache | Select-String -Pattern ('^'+[regex]::Escape($Key)+':[^=]+=') | Select-Object -First 1
    if ($value) { return $value.Line.Split('=', 2)[1] }
}
function Run([string] $Program,[string[]] $CommandArgs) {
    & $Program @CommandArgs
    if ($LASTEXITCODE -ne 0) { throw "$Program exited with status $LASTEXITCODE." }
}
$StudioBuild = (Resolve-Path -LiteralPath $StudioBuild).Path
$cache = Join-Path $StudioBuild 'CMakeCache.txt'
$cmake = CacheValue $cache 'CMAKE_COMMAND'
$gui = CacheValue $cache 'AEROGUI2_BUILD_DIR'
if (!$cmake -or !$gui) { throw 'Configure AeroStudio with its AeroGUI2 build first.' }
if (!$SkipBuild) {
    Run $cmake @('--build',$gui,'--config',$Configuration,'--parallel',"$Parallel",'--target','aero-viewer')
    Run $cmake @('--build',$StudioBuild,'--config',$Configuration,'--parallel',"$Parallel",'--target','studio_workbench_e2e_tests','motion_bundle_publisher_tests')
}
$studioBin = Join-Path $StudioBuild $Configuration
Run (Join-Path $studioBin 'motion_bundle_publisher_tests.exe') @()
if (!$OutputRoot) { $OutputRoot = Join-Path $StudioBuild 'Published Motion Runs' }
$null = New-Item -ItemType Directory -Path $OutputRoot -Force
$runDir = Join-Path (Resolve-Path -LiteralPath $OutputRoot).Path ('publish-'+[guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $runDir
$bundle = Join-Path $runDir 'Delivery.motionbundle'
$previous = $env:AEROSTUDIO_PUBLISHED_BUNDLE_DIR
try {
    $env:AEROSTUDIO_PUBLISHED_BUNDLE_DIR = $bundle
    Run (Join-Path $studioBin 'studio_workbench_e2e_tests.exe') @('MotionPublishedBundle')
} finally {
    $env:AEROSTUDIO_PUBLISHED_BUNDLE_DIR = $previous
}
$viewer = Join-Path (Join-Path $gui $Configuration) 'aero-viewer.exe'
$validator = Join-Path (Split-Path -Parent $PSScriptRoot) 'tools\test_published_motion_bundle.py'
$report = Join-Path $runDir 'report.json'
Run 'python' @($validator,'--bundle',$bundle,'--viewer',$viewer,'--require-font','--report',$report)
Write-Host "Published bundle: $bundle"
Write-Host "Verification report: $report"


$portable = Join-Path $runDir 'Portable Demo'
$null = New-Item -ItemType Directory -Path $portable
Copy-Item -LiteralPath $viewer -Destination $portable
Copy-Item -LiteralPath (Join-Path (Split-Path -Parent $viewer) 'aerogui_stdlib.dll') -Destination $portable
Copy-Item -LiteralPath $bundle -Destination $portable -Recurse
@'
@echo off
"%~dp0aero-viewer.exe" --motion-bundle "%~dp0Delivery.motionbundle" --stdlib-dll "%~dp0aerogui_stdlib.dll" --no-cache --width 480 --height 240
if errorlevel 1 pause
'@ | Set-Content -LiteralPath (Join-Path $portable 'Start-MotionDemo.cmd') -Encoding ASCII
Write-Host "Portable demo: $portable"
