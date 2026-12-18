[CmdletBinding()]
param(
    [string] $StudioBuild = (Join-Path (Split-Path -Parent $PSScriptRoot) 'build'),
    [string] $GuiBuild = '',
    [ValidateSet('Debug', 'Release', 'RelWithDebInfo', 'MinSizeRel')]
    [string] $Configuration = 'Release',
    [ValidateRange(1, 64)]
    [int] $Parallel = 4,
    [ValidateSet('sw', 'd3d11', 'gl')]
    [string[]] $Backends = @('sw', 'd3d11', 'gl'),
    [string] $OutputRoot = '',
    [string] $PreviewDriver = '',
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

function Invoke-Checked([string] $Program, [string[]] $CommandArgs) {
    & $Program @CommandArgs
    if ($LASTEXITCODE -ne 0) {
        throw "$Program exited with status $LASTEXITCODE."
    }
}

$StudioBuild = (Resolve-Path -LiteralPath $StudioBuild).Path
$cache = Join-Path $StudioBuild 'CMakeCache.txt'
$cmake = Read-CacheValue $cache 'CMAKE_COMMAND'
$configuredGui = Read-CacheValue $cache 'AEROGUI2_BUILD_DIR'
if (!$cmake -or !$configuredGui) { throw 'Configure AeroStudio with its AeroGUI2 build first.' }
if (!$GuiBuild) { $GuiBuild = $configuredGui }
$GuiBuild = (Resolve-Path -LiteralPath $GuiBuild).Path
if ($GuiBuild -ne (Resolve-Path -LiteralPath $configuredGui).Path) {
    throw 'Studio and the standalone viewer must use the same AeroGUI2 build.'
}
if (!$SkipBuild) {
    Invoke-Checked $cmake @('--build', $GuiBuild, '--config', $Configuration, '--parallel', "$Parallel",
        '--target', 'aero-viewer', 'aerogui_app_dev_host', 'aerogui_pkg_motion')
    Invoke-Checked $cmake @('--build', $StudioBuild, '--config', $Configuration, '--parallel', "$Parallel",
        '--target', 'studio_workbench_e2e_tests')
}
$studioTests = Join-Path (Join-Path $StudioBuild $Configuration) 'studio_workbench_e2e_tests.exe'
$viewer = Join-Path (Join-Path $GuiBuild $Configuration) 'aero-viewer.exe'
if (!$OutputRoot) { $OutputRoot = Join-Path $StudioBuild 'Motion Delivery Runs' }
$null = New-Item -ItemType Directory -Path $OutputRoot -Force
$run = Join-Path (Resolve-Path -LiteralPath $OutputRoot).Path ('run-' + [guid]::NewGuid().ToString('N'))
$source = Join-Path $run 'Studio output'
$package = Join-Path $run 'Standalone package'
$working = Join-Path $run 'Unrelated working directory'
$motion = Join-Path $package 'Motion'
$null = New-Item -ItemType Directory -Path @($source, $motion, $working)
Write-Host "Motion delivery run: $run"

$previous = $env:AEROSTUDIO_DELIVERY_FIXTURE_DIR
try {
    $env:AEROSTUDIO_DELIVERY_FIXTURE_DIR = $source
    Invoke-Checked $studioTests @('MotionStudioDeliveryFixture')
} finally {
    $env:AEROSTUDIO_DELIVERY_FIXTURE_DIR = $previous
}

$authored = Join-Path $source 'StudioDelivery.amob'
$deployed = Join-Path $motion 'StudioDelivery.amob'
Copy-Item -LiteralPath $authored -Destination $deployed
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'motion_delivery\MainWindow.xaml') -Destination $package
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'motion_delivery\MainWindow.rs') -Destination $package
$hash = (Get-FileHash -LiteralPath $authored -Algorithm SHA256).Hash
if ($hash -ne (Get-FileHash -LiteralPath $deployed -Algorithm SHA256).Hash) {
    throw 'The standalone package did not receive the exact Studio-saved AMOB.'
}

# Ship explicit loose resources, not the author's workspace or cache.
$textures = Join-Path $package 'textures'
$null = New-Item -ItemType Directory -Path $textures
Copy-Item -LiteralPath (Join-Path $source 'textures\DeliveryChip.png') -Destination $textures

$idle = @(34,85,170,255)
$hover = @(17,170,102,255)
$pressed = @(255,136,68,255)
$background = @(16,32,48,255)
$white = @(255,255,255,255)
$commands = [System.Collections.Generic.List[string]]::new()
$expected = [System.Collections.Generic.List[object]]::new()
function Pointer([string] $Kind, [int] $X, [int] $Y) {
    $commands.Add('--pointer')
    $commands.Add("$Kind,$X,$Y")
}
function Pixel([string] $Name, [int] $X, [int] $Y, [int[]] $Rgba) {
    $commands.Add('--probe')
    $commands.Add("$X,$Y")
    $expected.Add([pscustomobject]@{ name=$Name; x=$X; y=$Y; rgba=$Rgba })
}
function Pair([string] $Name, [int[]] $Left, [int[]] $Right) {
    Pixel "$Name/left" 48 48 $Left
    Pixel "$Name/right" 152 48 $Right
}
Pair 'Idle' $idle $idle
Pixel 'Hard clip/left' 88 48 $background
Pixel 'Hard clip/right' 192 48 $background
Pixel 'Loose texture/left' 86 30 $white
Pixel 'Loose texture/right' 190 30 $white
Pixel 'Host input/default' 115 100 @(80,80,80,255)
$commands.Add('--motion-number')
$commands.Add('DeliveryView,Progress,0.75')
Pixel 'Host input/applied' 115 100 @(68,204,255,255)
Pointer 'move' 48 48
Pair 'Hover A' $hover $idle
Pointer 'down' 48 48
Pair 'Pressed A' $pressed $idle
Pointer 'up' 48 48
Pair 'Released A' $hover $idle
Pointer 'move' 88 48
Pointer 'down' 88 48
Pointer 'up' 88 48
Pair 'Masked pointer ignored' $idle $idle
Pointer 'move' 152 48
Pair 'Hover B' $idle $hover
Pointer 'down' 152 48
Pair 'Pressed B' $idle $pressed
Pointer 'move' 48 48
Pair 'Drag B to A' $hover $pressed
Pointer 'up' 48 48
# Give the clip state machine a second update after transitioning out of Pressed.
Pointer 'move' 48 48
Pair 'Release over other instance' $hover $idle
Pointer 'down' 48 48
Pointer 'move' 8 8
Pointer 'up' 8 8
Pointer 'move' 8 8
Pair 'Release over empty space' $idle $idle

# The viewer writes binary P6 with this exact header. Count dark glyph pixels
# strictly inside the blue face, away from the face and mask edges.
function Get-LabelPixels([string] $Path, [int] $Left) {
    $header = [Text.Encoding]::ASCII.GetBytes("P6`n240 120`n255`n")
    $data = [IO.File]::ReadAllBytes($Path)
    if ($data.Length -ne ($header.Length + 240*120*3)) { throw "Unexpected image size: $Path" }
    for ($i=0; $i -lt $header.Length; ++$i) {
        if ($data[$i] -ne $header[$i]) { throw "Unexpected PPM header: $Path" }
    }
    $count = 0
    for ($y=57; $y -le 78; ++$y) {
        for ($x=$Left+9; $x -le $Left+30; ++$x) {
            $i = $header.Length + 3*(240*$y+$x)
            if ($data[$i] -ge 24 -and $data[$i] -le 40 -and
                $data[$i+1] -lt 72 -and $data[$i+2] -lt 142) { ++$count }
        }
    }
    return $count
}

$labelPixels = [ordered]@{}
$reports = [ordered]@{}
Push-Location -LiteralPath $working
try {
    foreach ($backend in $Backends) {
        $ppm = Join-Path $run "$backend-final.ppm"
        $argv = @('--dir', $package, '--no-cache', '--headless', '--backend', $backend,
                  '--width', '240', '--height', '120', '--frames', '3', '--out', $ppm) + $commands.ToArray()
        $lines = @(& $viewer @argv)
        $status = $LASTEXITCODE
        $lines | Set-Content -LiteralPath (Join-Path $run "$backend-viewer.log") -Encoding UTF8
        if ($status -ne 0) { throw "Standalone $backend viewer exited with status $status." }
        $samples = @($lines | Where-Object { $_ -match '^AERO_PROBE ' })
        if ($samples.Count -ne $expected.Count) {
            throw "$backend returned $($samples.Count) of $($expected.Count) expected probes."
        }
        $results = for ($i = 0; $i -lt $samples.Count; ++$i) {
            $e = $expected[$i]
            if ($samples[$i] -notmatch '^AERO_PROBE (\d+),(\d+) (\d+),(\d+),(\d+),(\d+)$') {
                throw "Malformed $backend probe: $($samples[$i])"
            }
            $actual = @([int]$Matches[3],[int]$Matches[4],[int]$Matches[5],[int]$Matches[6])
            if ([int]$Matches[1] -ne $e.x -or [int]$Matches[2] -ne $e.y) {
                throw "Unexpected $backend coordinates: $($samples[$i])"
            }
            for ($c = 0; $c -lt 4; ++$c) {
                if ([Math]::Abs($actual[$c] - $e.rgba[$c]) -gt 3) {
                    throw "$backend $($e.name): expected $($e.rgba -join ','), measured $($actual -join ',')."
                }
            }
            [pscustomobject]@{ name=$e.name; x=$e.x; y=$e.y; rgba=$actual }
        }
        $counts = @((Get-LabelPixels $ppm 24), (Get-LabelPixels $ppm 128))
        if ($counts[0] -lt 8 -or $counts[1] -lt 8) {
            throw "$backend did not render both editable text labels: $($counts -join ',') glyph pixels."
        }
        $labelPixels[$backend] = $counts
        $reports[$backend] = @($results)
        Write-Host "$backend PASS ($($samples.Count) native pixel and interaction probes)"
    }
} finally {
    Pop-Location
}

if ($hash -ne (Get-FileHash -LiteralPath $deployed -Algorithm SHA256).Hash) {
    throw 'The standalone loader changed the shipped AMOB.'
}
$report = [ordered]@{
    asset_sha256 = $hash.ToLowerInvariant()
    studio_asset = $authored
    standalone_package = $package
    standalone_viewer = $viewer
    editable_text_pixels = $labelPixels
    backends = $reports
}
if ($PreviewDriver) {
    $previewReport = Join-Path $run 'studio-preview.json'
    $previewCheck = Join-Path (Split-Path -Parent $PSScriptRoot) 'tools\test_motion_delivery_preview.py'
    Invoke-Checked 'python' (@($previewCheck, '--asset', $authored, '--driver', $PreviewDriver,
                              '--report', $previewReport, '--backends') + $Backends)
    $preview = Get-Content -LiteralPath $previewReport -Raw | ConvertFrom-Json
    if ($preview.asset_sha256 -ne $report.asset_sha256) { throw 'Studio preview checked different AMOB bytes.' }
    foreach ($backend in $Backends) {
        $measurements = $preview.backends.PSObject.Properties[$backend].Value.idle_instances
        for ($i = 0; $i -lt 2; ++$i) {
            for ($c = 0; $c -lt 3; ++$c) {
                if ([Math]::Abs($reports[$backend][$i].rgba[$c] - $measurements[$i].inside_rgb[$c]) -gt 7) {
                    throw "$backend idle pixels differ between Studio preview and standalone MotionView."
                }
                if ([Math]::Abs($reports[$backend][4+$i].rgba[$c] - $measurements[$i].texture_center_rgb[$c]) -gt 7) {
                    throw "$backend texture pixels differ between Studio preview and standalone MotionView."
                }
            }
        }
    }
    $report['studio_preview'] = $preview
}
$reportPath = Join-Path $run 'report.json'
$report | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $reportPath -Encoding UTF8
Write-Host "Motion delivery PASS. Report: $reportPath"
