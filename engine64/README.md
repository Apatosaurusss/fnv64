# NV64 engine

Separate 64-bit engine reimplementation. Original `src/`, `include/`, and
`build/units.json` remain the 32-bit byte-match reference.

## Build

Use a 64-bit C++20 toolchain:

```sh
cmake -S engine64 -B build-nv64 -A x64
cmake --build build-nv64 --config Release
```

On non-MSVC generators, select a 64-bit C++ compiler and omit `-A x64`.

## Current slice

`nv64_engine --data <Fallout Data directory>` checks for `FalloutNV.esm`,
counts plugin and BSA files, and parses each BSA v104 header. It rejects
truncated headers, invalid signatures, unsupported versions, and folder-record
tables that extend past the archive. It does not extract assets yet.

No game content ships here. This is bootstrap code, not a playable engine.
Next: parse archive records and plugin data, then load world assets.
