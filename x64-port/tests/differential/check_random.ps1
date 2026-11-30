param(
    [string]$CompilerRoot = 'C:\msvc\sp1',
    [string]$CMake = 'cmake'
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path
$source = Join-Path $repo 'x64-port'
$build = Join-Path $source 'build'

& (Join-Path $PSScriptRoot 'build_random_reference.ps1') -CompilerRoot $CompilerRoot
& $CMake -S $source -B $build -A x64 -DFNV64_BUILD_DIFFERENTIAL=ON
if ($LASTEXITCODE -ne 0) { throw "x64 configuration failed with exit code $LASTEXITCODE" }
& $CMake --build $build --config Release --target fnv64_random_port_driver
if ($LASTEXITCODE -ne 0) { throw "x64 driver build failed with exit code $LASTEXITCODE" }

$reference = @(& (Join-Path $build 'random-differential/random_ref.exe'))
if ($LASTEXITCODE -ne 0) { throw "x86 reference driver failed with exit code $LASTEXITCODE" }
$port = @(& (Join-Path $build 'Release/fnv64_random_port_driver.exe'))
if ($LASTEXITCODE -ne 0) { throw "x64 driver failed with exit code $LASTEXITCODE" }

$expected = 21137
if ($reference.Count -ne $expected -or $port.Count -ne $expected) {
    throw "Expected $expected rows. x86: $($reference.Count). x64: $($port.Count)."
}
for ($i = 0; $i -lt $expected; ++$i) {
    if ($reference[$i] -cne $port[$i]) {
        throw "Row $($i + 1) differs. x86: $($reference[$i]). x64: $($port[$i])."
    }
}
Write-Output "Matched all $expected x86 and x64 RNG rows."
