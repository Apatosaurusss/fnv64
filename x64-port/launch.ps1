param(
    [string]$DataDir = 'C:\Program Files\GOG Galaxy\Games\Fallout New Vegas\Data'
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $PSScriptRoot 'build\Release\fnv64_x64.exe'
$logDir = Join-Path $repoRoot 'logs'

if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw "x64 executable not found. Build it first: $exe"
}
if (-not (Test-Path -LiteralPath $DataDir -PathType Container)) {
    throw "Data directory not found: $DataDir. Pass -DataDir with your GOG installation's Data directory."
}

New-Item -ItemType Directory -Force -Path $logDir | Out-Null
Set-Location $repoRoot

"[$(Get-Date -Format o)] launch: `"$exe`" `"$DataDir`"" | Add-Content (Join-Path $logDir 'launch.log')
& $exe $DataDir 2>&1 | Tee-Object -FilePath (Join-Path $logDir 'console.log') -Append
if ($LASTEXITCODE -ne 0) {
    throw "x64 startup scan failed with exit code $LASTEXITCODE. See logs\console.log and logs\fnv64.log."
}

$archive = Get-ChildItem -LiteralPath $DataDir -Filter '*.bsa' -File | Sort-Object Name | Select-Object -First 1
if (-not $archive) {
    throw "No BSA archives found in $DataDir; startup scan succeeded, but archive read could not be demonstrated."
}
"[$(Get-Date -Format o)] archive check: `"$($archive.FullName)`"" | Add-Content (Join-Path $logDir 'launch.log')
& $exe --check-bsa $archive.FullName 2>&1 | Tee-Object -FilePath (Join-Path $logDir 'console.log') -Append
if ($LASTEXITCODE -ne 0) {
    throw "BSA read failed with exit code $LASTEXITCODE. See logs\console.log and logs\fnv64.log."
}

$basePlugin = Join-Path $DataDir 'FalloutNV.esm'
if (Test-Path -LiteralPath $basePlugin -PathType Leaf) {
    "[$(Get-Date -Format o)] plugin header: `"$basePlugin`"" | Add-Content (Join-Path $logDir 'launch.log')
    & $exe --inspect-plugin $basePlugin 2>&1 | Tee-Object -FilePath (Join-Path $logDir 'console.log') -Append
    if ($LASTEXITCODE -ne 0) {
        throw "Plugin header read failed with exit code $LASTEXITCODE. See logs\console.log and logs\fnv64.log."
    }
}
