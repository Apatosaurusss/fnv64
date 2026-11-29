# Differential checks against the reference

These drivers run the same inputs through the 32-bit reference source and through the x64 port, and the outputs must
be identical. They are how `path_build_absolute` was checked: 160 cases, 320 lines of output, zero differences.

Running the reference needs the Visual C++ 2008 SP1 folder that `build_and_match.py` already uses
(`FNV_MSVC9_ROOT`, here `C:\msvc\sp1`). The port side uses the x64 target's CMake build.

## 1. Build the reference driver (32-bit)

From the repository root:

```powershell
python -c "import sys;sys.path.insert(0,'tools');import msvc;print(msvc.run('cl','sp1',['/nologo','/c','/MT','/Od','/Oy-','/GS','/EHsc','/Fodifferential\\nipath.obj','src/gamebryo2.2/corelibs/nisystem/nipath.cpp']))"
python -c "import sys;sys.path.insert(0,'tools');import msvc;print(msvc.run('cl','sp1',['/nologo','/MT','/Od','/Oy-','/GS','/EHsc','/Fedifferential\\driver_reference.exe','x64-port\\tests\\differential\\driver_reference.cpp','differential\\nipath.obj']))"
```

## 2. Build the port driver (x64)

```powershell
cmake -S x64-port -B x64-port/build -A x64 -DFNV64_BUILD_DIFFERENTIAL=ON
cmake --build x64-port/build --config Release --target fnv64_path_port_driver
```

## 3. Compare

```powershell
python x64-port\tests\differential\gen_path_corpus.py differential\corpus.txt
differential\driver_reference.exe differential\corpus.txt > differential\out32.txt
x64-port\build\Release\fnv64_path_port_driver.exe differential\corpus.txt > differential\out64.txt
fc differential\out32.txt differential\out64.txt
```

`--steps` compares the four primitives one at a time instead of only the joined result, so a mismatch names the step that
differs: `S<changed>` is `path_standardize`, `D` is `path_remove_dot_slash`, `R` is `path_is_relative`, `P` is
`path_skip_prefix`. Both sides write 1,600 lines for the 160-case corpus.

```powershell
differential\driver_reference.exe --steps differential\corpus.txt > differential\steps32.txt
x64-port\build\Release\fnv64_path_port_driver.exe --steps differential\corpus.txt > differential\steps64.txt
fc differential\steps32.txt differential\steps64.txt
```

`--debug <path>` on either driver prints the intermediate result of each step (`standardize`, `dot`, `relative`,
`skip`, `parent`) for one input, which is what localized the first real difference.

## What the first run found

`Path_IsRelative` compares a lower-cased first character against `'A'`..`'Z'`:

```c
c1stChar = (char)FUN_00eca7f4(c1stChar);
if (c2ndChar != ':' || (unsigned char)(c1stChar - 'A') > 25)
    return true;
```

`FUN_00eca7f4` is an unidentified CRT alias. Reading it as `tolower` makes the drive-letter test unreachable, so
`C:\Games\FNV` counts as relative and the parent-removal pass mangles it. With `toupper` the reference and the port agree
on all 320 lines, so the alias is `toupper` and the port's `path_is_relative` is correct as written.

That is also why the small-buffer and empty-base cases in `test_path_util.cpp` carry expected values from this harness
rather than from reading the source: the source alone is ambiguous where an alias is unnamed.
