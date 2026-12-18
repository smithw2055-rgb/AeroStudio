[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $StudioBuild,
    [Parameter(Mandatory)] [string] $EngineBuild
)
$ErrorActionPreference = 'Stop'
$StudioBuild = (Resolve-Path -LiteralPath $StudioBuild).Path
$EngineBuild = (Resolve-Path -LiteralPath $EngineBuild).Path
if (!(Select-String -LiteralPath (Join-Path $EngineBuild 'CMakeCache.txt') -Pattern '^AEROENGINE_HUD_INPUT_PROBE:BOOL=ON$' -Quiet)) {
    throw 'Use a Windows test SDK configured with -DAEROENGINE_HUD_INPUT_PROBE=ON.'
}
$driver = Join-Path $StudioBuild 'Release\bridge_spi_and_ipc_host_tests.exe'
$export = @(& $driver PublishedUserControlEvent $EngineBuild --keyboard-fixture)
$export | Write-Host
if ($LASTEXITCODE -ne 0) { throw "Live or export failed ($LASTEXITCODE)." }

# Only use the unique, freshly generated fixture ID. Never execute command lines from logs.
$line = @($export -cmatch '^Player: ')
if ($line.Count -ne 1 -or $line[0] -notmatch '[\\/]temp[\\/]+(hud_parity_[0-9]+)[\\/]+player[\\/]+AeroGame\.exe"?$') {
    throw 'Expected one generated keyboard fixture.'
}
$fixture = Join-Path $StudioBuild ('temp\' + $Matches[1])
function Test-Export([string] $Exe, [string] $Mode) {
    $exePath = Join-Path $fixture $Exe
    $boot = @($export -cmatch ("\[AeroShip\] Booted .*mode=$Mode, entryScene=scenes/Inventory\.ascene, pakHash=(0x[0-9a-f]+),"))
    if ($boot.Count -ne 1 -or $boot[0] -notmatch 'pakHash=(0x[0-9a-f]+),') { throw "No unique export for $Mode." }
    $digest = $Matches[1]
    Push-Location -LiteralPath (Split-Path -Parent $exePath)
    try {
        foreach ($probe in @('--test-hud-input','--test-hud-gamepad')) {
            $gamepad = $probe -eq '--test-hud-gamepad'
            $tag = if ($gamepad) { 'HudGamepad' } else { 'HudInput' }
            $out = @(& $exePath --frames 10 $probe)
            $out | Write-Host
            if ($LASTEXITCODE -ne 0 -or ($out -match '\[(ScriptError|EngineError)\]') -or
                !($out -cmatch ("\[AeroShip\] Booted .*mode=$Mode, entryScene=scenes/Inventory\.ascene, pakHash=$digest, .*frames=10,"))) {
                throw "$Mode probe failed or mounted a different package."
            }
            # Older players ignore unknown switches; exit code 0 alone is insufficient.
            $trace = @($out -cmatch "^\[$tag\]")
            $hits = if ($gamepad) { @(0, 0, 0, 1, 1, 1, 11, 11, 11, 12) } else { @(0, 0, 1, 1, 11, 11, 12, 12, 112, 113) }
            if ($trace.Count -ne $hits.Count) { throw "$Mode : expected ten HUD input records." }
            for ($i = 0; $i -lt $hits.Count; ++$i) {
                if ($trace[$i] -cnotmatch ("^\[$tag\] frame=$i, label=Hits: " + $hits[$i] + ', rasters=[1-9][0-9]*$')) {
                    throw "Unexpected $Mode frame $i : $($trace[$i])"
                }
            }
            Write-Host "[PASS] $Mode $tag : $($hits -join ' -> ')"
        }
    } finally { Pop-Location }
}
Test-Export 'player\AeroGame.exe' 'PrebuiltPlayer'
Test-Export 'native\ship_build\Release\Inventory.exe' 'NativeAOT'
