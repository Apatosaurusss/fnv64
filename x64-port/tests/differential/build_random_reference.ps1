param([string]$CompilerRoot = 'C:\msvc\sp1')

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path
$source = Get-Content -Raw (Join-Path $repo 'src/bscore/bsrandom.cpp')
$constructor = $source.IndexOf('MersenneTwister::MersenneTwister()')
$unrelated = $source.IndexOf('#include "bsrandom_precipitation.h"')
$generator = $source.IndexOf('unsigned int MersenneTwister::GetRandomUInt(unsigned int bound)')
$end = $source.IndexOf('extern ProcessLists')
if ($constructor -lt 0 -or $unrelated -le $constructor -or $generator -le $unrelated -or $end -le $generator) {
    throw 'BSRandom reference slice markers are missing'
}
$output = Join-Path $repo 'x64-port/build/random-differential'
New-Item -ItemType Directory -Force $output | Out-Null
$slice = $source.Substring($constructor, $unrelated - $constructor) + $source.Substring($generator, $end - $generator)
$inline = Get-Content -Raw (Join-Path $repo 'src/bscore/bsrandom.inl')
$floatStart = $inline.IndexOf('inline MersenneTwister* MersenneTwister::GetRandomGenerator()')
$floatEnd = $inline.IndexOf('#include "bsrandom_singleton.h"')
if ($floatStart -lt 0 -or $floatEnd -le $floatStart) { throw 'BSRandom float slice markers are missing' }
$slice += $inline.Substring($floatStart, $floatEnd - $floatStart)
Set-Content (Join-Path $output 'random_reference_slice.hpp') $slice -Encoding ascii
$env:INCLUDE = "$CompilerRoot\VC\include;$CompilerRoot\SDK\Include"
$env:LIB = "$CompilerRoot\VC\lib;$CompilerRoot\SDK\Lib"
& "$CompilerRoot\VC\bin\cl.exe" /nologo /MT /Od /DFNV_RANDOM_REFERENCE "/I$output" "/Fo$output/driver.obj" "/Fe$output/random_ref.exe" (Join-Path $PSScriptRoot 'driver_random.cpp') /link kernel32.lib
if ($LASTEXITCODE -ne 0) { throw "x86 reference build failed with exit code $LASTEXITCODE" }
