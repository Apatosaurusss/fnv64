param(
    [string]$DataDir = 'C:\Program Files\GOG Galaxy\Games\Fallout New Vegas\Data',
    [string]$ExePath = (Join-Path $PSScriptRoot 'build\Release\fnv64_x64.exe')
)

$ErrorActionPreference = 'Stop'

if (-not (Test-Path -LiteralPath $DataDir -PathType Container)) {
    throw "Game Data directory not found: $DataDir"
}
if (-not (Test-Path -LiteralPath $ExePath -PathType Leaf)) {
    throw "x64 executable not found: $ExePath. Build x64-port first."
}

# Keep masters before every dependent. This is the installed GOG base game and DLC set.
$pluginNames = @(
    'FalloutNV.esm',
    'DeadMoney.esm',
    'HonestHearts.esm',
    'OldWorldBlues.esm',
    'LonesomeRoad.esm',
    'GunRunnersArsenal.esm',
    'ClassicPack.esm',
    'MercenaryPack.esm',
    'CaravanPack.esm',
    'TribalPack.esm'
)

$pluginPaths = @()
foreach ($pluginName in $pluginNames) {
    $pluginPath = Join-Path $DataDir $pluginName
    if (-not (Test-Path -LiteralPath $pluginPath -PathType Leaf)) {
        throw "Required GOG plugin not found: $pluginPath"
    }
    $pluginPaths += $pluginPath
}

$totalSupported = 0
foreach ($pluginPath in $pluginPaths) {
    Write-Output "Checking $([IO.Path]::GetFileName($pluginPath))"
    $outputLines = & $ExePath --check-ported-forms $pluginPath
    $commandCode = $LASTEXITCODE
    $outputLines | ForEach-Object { Write-Output $_ }
    if ($commandCode -ne 0) {
        throw "Form sweep failed for $pluginPath (exit $commandCode)."
    }
    $header = [string]($outputLines | Select-Object -First 1)
    $matchResult = [regex]::Match($header, '^Supported retail records: (\d+), decoded: (\d+), rejected: (\d+)$')
    if (-not $matchResult.Success -or $matchResult.Groups[1].Value -ne $matchResult.Groups[2].Value -or
        $matchResult.Groups[3].Value -ne '0') {
        throw "Form sweep did not confirm zero rejected records for $pluginPath."
    }
    $totalSupported += [int]$matchResult.Groups[1].Value
}

Write-Output "Total supported retail records decoded: $totalSupported"
Write-Output 'Checking ordered STAT construction and overrides'
$loadOutput = & $ExePath --index-loaded-stats @pluginPaths
$loadCode = $LASTEXITCODE
$loadOutput | ForEach-Object { Write-Output $_ }
if ($loadCode -ne 0) {
    throw "Ordered STAT load failed (exit $loadCode)."
}
$loadSummary = [string]($loadOutput | Select-Object -First 1)
if ($loadSummary -notmatch 'failed: 0, type mismatches: 0') {
    throw 'Ordered STAT load did not confirm zero failures and type mismatches.'
}
if (-not ($loadOutput -match 'arena live bytes 0')) {
    throw 'Ordered STAT load did not release every form allocation.'
}

Write-Output 'Retail form checks passed.'
