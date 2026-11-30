param([string]$CompilerRoot = 'C:\msvc\sp1')

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path
$sourceDir = Join-Path $repo 'src/bscore'
$source = Get-Content -Raw (Join-Path $sourceDir 'scrapheap.cpp')
$start = $source.IndexOf('struct FUN_00aa54a0_s')
$end = $source.IndexOf('struct FUN_00aa59b0_shell')
if ($start -lt 0 -or $end -le $start) { throw 'ScrapHeap reference slice markers are missing' }
$output = Join-Path $repo 'x64-port/build/scrap-differential'
New-Item -ItemType Directory -Force $output | Out-Null
$includes = @'
#include "MemoryManager.h"
#include "RecursiveSpinLock.h"
#include "scrapheap_decls.h"
'@
Set-Content (Join-Path $output 'scrap_reference_slice.hpp') ($includes + "`n" + $source.Substring($start, $end - $start)) -Encoding ascii
$env:INCLUDE = "$CompilerRoot\VC\include;$CompilerRoot\SDK\Include"
$env:LIB = "$CompilerRoot\VC\lib;$CompilerRoot\SDK\Lib"
& "$CompilerRoot\VC\bin\cl.exe" /nologo /MT /O2 /Gy /DFNV_SCRAP_REFERENCE "/I$output" "/I$sourceDir" "/I$repo/include" "/Fo$output/driver.obj" "/Fe$output/scrap_ref.exe" (Join-Path $PSScriptRoot 'driver_scrap.cpp') /link /OPT:REF kernel32.lib
if ($LASTEXITCODE -ne 0) { throw "x86 reference build failed with exit code $LASTEXITCODE" }
