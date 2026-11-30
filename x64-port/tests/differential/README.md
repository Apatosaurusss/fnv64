# Differential checks against the reference

These drivers run the same inputs through the 32-bit reference source and through the x64 port, and the outputs must
match. The reference is compiled with the Visual C++ 2008 SP1 folder that `build_and_match.py` already uses
(`FNV_MSVC9_ROOT`, here `C:\msvc\sp1`); the port side uses the x64 target's CMake build with
`-DFNV64_BUILD_DIFFERENTIAL=ON`.

## Path helpers

Reference object: `src/gamebryo2.2/corelibs/nisystem/nipath.cpp`, flags `/MT /Od /Oy- /GS /EHsc /Gy`.

```powershell
python -c "import sys;sys.path.insert(0,'tools');import msvc;print(msvc.run('cl','sp1',['/nologo','/c','/MT','/Od','/Oy-','/GS','/EHsc','/Fodifferential/nipath.obj','src/gamebryo2.2/corelibs/nisystem/nipath.cpp']))"
python -c "import sys;sys.path.insert(0,'tools');import msvc;print(msvc.run('cl','sp1',['/nologo','/MT','/Od','/Oy-','/GS','/EHsc','/Fedifferential/driver_path_reference.exe','x64-port/tests/differential/driver_path_reference.cpp','differential/nipath.obj']))"

cmake -S x64-port -B x64-port/build -A x64 -DFNV64_BUILD_DIFFERENTIAL=ON
cmake --build x64-port/build --config Release --target fnv64_path_port_driver

python x64-port\tests\differential\gen_path_corpus.py differential\corpus.txt
differential/driver_path_reference.exe differential\corpus.txt > differential\out32.txt
x64-port\build\Release\fnv64_path_port_driver.exe differential\corpus.txt > differential\out64.txt
fc differential\out32.txt differential\out64.txt
```

`--steps` compares the four primitives one at a time instead of only the joined result, so a mismatch names the step:
`S<changed>` is `path_standardize`, `D` is `path_remove_dot_slash`, `R` is `path_is_relative`, `P` is
`path_skip_prefix`.

Result: 160 cases, 320 lines of joined output and 1,600 step lines, identical.

The first run disagreed on 40 of 320 lines. `--debug <path>` localized it in one step: `Path_IsRelative` lower-cases
the first character and compares it against `'A'..'Z'`, which only works if `FUN_00eca7f4` is `toupper`. The recipe
binds that address to `_toupper` (`x64-port/ALIASES.md`), so the alias table had been read as `tolower`.

## Ray and triangle intersection

Reference object: `src/gamebryo2.2/corelibs/nicollision/nicollisionutils.cpp`, flags `/MT /O2 /GS /EHsc /Gy`.

That unit needs `NiPosData::ComputePositionAtTime(float, const NiPoint3&)`, which has no body in the tree. Both its
overloads are bound to address `0x004a3760`, and the pointer-out one is defined in
`src/gamebryo2.2/corelibs/nianimation/niposdata.inl` as `pOut->Set(fTime*pIn->x, ...)`. Identical address means
identical code, so the driver supplies exactly that body.

```powershell
New-Item -ItemType Directory -Force differential | Out-Null
python -c "import sys,os;sys.path.insert(0,'tools');import msvc;repo=os.getcwd();print(msvc.run('cl','sp1',['/nologo','/c','/MT','/O2','/GS','/EHsc','/Gy','/I'+os.path.join(repo,'include'),'/I'+os.path.join(repo,'src/gamebryo2.2/corelibs/nicollision'),'/Fodifferential/collision.obj','src/gamebryo2.2/corelibs/nicollision/nicollisionutils.cpp']))"
python -c "import sys,os;sys.path.insert(0,'tools');import msvc;repo=os.getcwd();print(msvc.run('cl','sp1',['/nologo','/MT','/O2','/GS','/EHsc','/Gy','/I'+os.path.join(repo,'include'),'/I'+os.path.join(repo,'src/gamebryo2.2/corelibs/nicollision'),'/Fedifferential/driver_ray_reference.exe','x64-port/tests/differential/driver_ray_reference.cpp','differential/collision.obj']))"

cmake --build x64-port/build --config Release --target fnv64_ray_port_driver

python x64-port\tests\differential\gen_ray_corpus.py differential\ray_corpus.txt
differential/driver_ray_reference.exe differential\ray_corpus.txt > differential\ray32.txt
x64-port\build\Release\fnv64_ray_port_driver.exe differential\ray_corpus.txt > differential\ray64.txt
python x64-port\tests\differential\compare_ray.py differential\ray32.txt differential\ray64.txt
```

The comparison uses a tolerance rather than bit equality because the reference is x87 and the port is SSE; in practice
the 3,046 cases came out identical (`worst relative error 0`). Two things it must not compare blindly:

- `hit` is only written when the intersection succeeds. On a miss the reference leaves the caller's `NiPoint3`
  untouched, so those bytes are indeterminate there and only `u`, `v` and `t` are meaningful.
- `u`, `v` and `t` **are** written before each early return, so they are compared on misses too.

## Scrap heap allocation and release

Run these from the repository root. The script compiles the unmodified bodies at
0x00aa54a0 and 0x00aa5610 with MSVC 2008 SP1. The driver supplies the initial
reservation and the manager's two OS page operations.

```powershell
./x64-port/tests/differential/build_scrap_reference.ps1
cmake -S x64-port -B x64-port/build -A x64 -DFNV64_BUILD_DIFFERENTIAL=ON
cmake --build x64-port/build --config Release --target fnv64_scrap_port_driver
./x64-port/build/scrap-differential/scrap_ref.exe
./x64-port/build/Release/fnv64_scrap_port_driver.exe
```

The two drivers should exit zero and print the same four lines. The comparison
covers live data after an out-of-order free, reuse after tail rewind, and the
committed extent going from 512 KiB to 256 KiB to 128 KiB and back to 512 KiB.
The x86 driver reads the reference's commit cursor. The x64 driver queries
Windows for the committed region.

## Seeded BSRandom

Run `./x64-port/tests/differential/check_random.ps1` from PowerShell. Pass
`-CMake <path>` or `-CompilerRoot <path>` if the defaults are unavailable.
The command builds both drivers and checks all 21,137 rows, including 512
rows of interleaved shared generator calls and 3,125 rows covering signed
unit and angle draws. The reference driver uses the original constructor,
seed routine, bounded overload, unit float, and boolean routines. The twist
words at 0x011ac3b0 and the unbounded wrapper at 0x00476be0 were verified in
the installed GOG executable. The ranged float comparison executes the x87
instruction sequence observed at 0x00476b90 on the reference side. Float
results are compared by their 32-bit representation.
