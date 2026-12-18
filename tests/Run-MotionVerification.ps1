[CmdletBinding()]
param(
    [string] $StudioBuild = (Join-Path (Split-Path -Parent $PSScriptRoot) 'build'),
    [string] $GuiBuild = '',
    [ValidateSet('Debug', 'Release', 'RelWithDebInfo', 'MinSizeRel')]
    [string] $Configuration = 'Release',
    [ValidateRange(1, 64)]
    [int] $Parallel = 4,
    [switch] $SkipBuild
)

$ErrorActionPreference = 'Stop'

function Read-CacheValue([string] $Cache, [string] $Key) {
    $line = Get-Content -LiteralPath $Cache |
        Select-String -Pattern ('^' + [regex]::Escape($Key) + ':[^=]+=') |
        Select-Object -First 1
    if ($line) { return $line.Line.Split('=', 2)[1] }
    return ''
}

function Run-Checked([string] $Program, [string[]] $ProgramArgs) {
    & $Program @ProgramArgs
    if ($LASTEXITCODE -ne 0) {
        throw ('{0} failed ({1}): {2}' -f $Program, $LASTEXITCODE, ($ProgramArgs -join ' '))
    }
}

$StudioBuild = (Resolve-Path -LiteralPath $StudioBuild).Path
$cache = Join-Path $StudioBuild 'CMakeCache.txt'
$cmake = Read-CacheValue $cache 'CMAKE_COMMAND'
if (!$cmake) { throw 'Configure AeroStudio with CMake before running this gate.' }
$ctest = Join-Path (Split-Path -Parent $cmake) 'ctest.exe'

$configuredGui = Read-CacheValue $cache 'AEROGUI2_BUILD_DIR'
if (!$GuiBuild) { $GuiBuild = $configuredGui }
if (!$GuiBuild) { throw 'Supply -GuiBuild, or configure AEROGUI2_BUILD_DIR in the Studio build.' }
$GuiBuild = (Resolve-Path -LiteralPath $GuiBuild).Path
if ($configuredGui -and $GuiBuild -ne (Resolve-Path -LiteralPath $configuredGui).Path) {
    throw 'The selected AeroGUI2 build must be the same build AeroStudio links.'
}

if (!$SkipBuild) {
    Run-Checked $cmake @('--build', $GuiBuild, '--config', $Configuration, '--parallel', "$Parallel",
        '--target', 'aerogui_app_dev_host', 'aerogui_motion', 'aerogui_pkg_motion', 'unified_motion_runtime_tests')
    Run-Checked $cmake @('--build', $StudioBuild, '--config', $Configuration, '--parallel', "$Parallel",
        '--target', 'bridge_spi_and_ipc_host_tests', 'authoring_controllers_tests', 'studio_workbench_e2e_tests', 'motion_editor_c99_test',
        'motion_vector_export_tests', 'motion_editor_live_patch_tests', 'motion_bundle_publisher_tests')
}

# Use the official CTest registrations rather than repeating feature names.
# The Studio regex includes new Motion cases automatically, plus the existing
# interactive preview which does not start with Motion.
Run-Checked $ctest @('--test-dir', $GuiBuild, '-C', $Configuration, '--output-on-failure',
    '--no-tests=error', '-R', '^unified_motion_runtime_tests$')
Run-Checked $ctest @('--test-dir', $StudioBuild, '-C', $Configuration, '--output-on-failure',
    '--no-tests=error', '-R', '^(bridge_spi_and_ipc_host_tests\.MotionPackageLive|authoring_controllers_tests|studio_workbench_e2e_tests\.(Motion.*|StudioShapeListenerPreview)|motion_(editor_c99_test|editor_live_patch_tests|vector_export_tests|bundle_publisher_tests))$')
