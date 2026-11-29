# Port source selection map

## What the current tree represents

The existing source is a function-by-function reconstruction of the **32-bit Windows Steam executable, version 1.4.0.525**. `build/units.json` is its build recipe: each unit records a source file, compiler identity, compile flags, function addresses and sizes, symbols, literals, and exception-handler tails. Those addresses and layouts describe the original x86 image. The build's purpose is exact byte matching, not providing a portable game engine API.

Files named as variants are not automatically separate game versions and are not a safe deduplication list. They can exist because the byte-match recipe needs different compiler settings for different functions, because a function is being staged with corrected declarations, or because the executable contains another compiled copy at another address. For example, `src/tesobjecttree_o2_variant.cpp` says it was generated to recover prologues that the main `/Od` flags could not produce; `src/effectsetting_decl_variant.cpp` describes a paused function staged with corrected declarations; and `src/falloutcharacterprogression_copies_033.cpp` explicitly lists a second copy at another address. Treat each file's comments and corresponding recipe entry as evidence.

Name fragments that map directly to compiler options include `_o2` (`/O2`), `_od` (`/Od`), `_ob1` (`/Ob1`), `_gs` (`/GS`), and `_ehsc` (exception-handling mode). `rtm`, `sp1`, and `vc8` are recipe compiler identities, not x64/x86 selectors. Compound suffixes such as `_o2_nood_variant` describe a combination that needs to be read with the unit flags and source comments. Fragments such as `_iso`, `_rtti`, `_decl`, `_copies`, and generated `staging` or `unmapped` paths need source-by-source interpretation; their names alone do not establish equivalence.

## What belongs in the x64 port

Classify dependencies before moving any implementation:

| Candidate | Port treatment |
| --- | --- |
| Pure algorithms and format parsing | Good early candidates. Replace assumptions about `long`, pointer width, alignment, endianness, and undefined behavior with explicit types and checks. |
| Serialized constants and file layouts | Keep format values and fixed-width fields; define explicit packing only where the file format requires it. Validate offsets and sizes against real installed files and synthetic fixtures. |
| File, memory, thread, timing, window, audio, graphics, and input services | Put behind explicit x64 platform interfaces. Reimplement behavior instead of carrying x86 imports, calling conventions, or address bindings. |
| Runtime object layouts, vtables, RTTI, globals, and pointer-bearing structures | Do not reuse as x64 layouts. Recover semantic fields and relationships, then define new ownership and ABI-safe types. |
| Fixed addresses, inline assembly, x86 thunks, and assumptions tied to ECX/stack layout | Reimplement or replace; never carry the original absolute address or calling convention into the x64 process. |
| Variant or copy translation units | Leave in the reference build. Select individual function bodies only after tracing their `units.json` entry, declarations, dependencies, and whether the recipe marks multiple addresses/copies. |

For each candidate, record: original function/data symbol and address; all recipe units or copies that define/reference it; dependent types and globals; any address binding, assembly, compiler-specific behavior, or external library; observed behavior; and the new x64 interface plus validation evidence. Start with leaf functions that consume explicit buffers and produce explicit results. Do not port whole classes just because their declarations are nearby.

## Worked example: `TESFile`

`TESFile` is the class the port needs first, and the one the 32-bit tree has now named in detail. Its unit is a good test of the classification above: small enough to read in full, central enough that everything else touches it.

`build/units.json` entry: `src/fallout_shared/tesfile.cpp`, compiler `sp1`, flags `/MT /Od /Oy- /GS /EHsc /Gy`, **87 functions, 13,522 bytes**, 349 referenced symbols, four EH tails:

| EH tail | Parent |
| --- | --- |
| `0x00eeea00` | constructor `0x00470710` |
| `0x00eeea70` | destructor `0x004709f0` |
| `0x00eeeb20` | `TESFile::ClearTempIDOwner` `0x00473d90` |
| `0x00eeeb50` | `TESFile::DecompressCurrentForm` `0x004740a0` |

### Dependency buckets

Counting the owning class of each referenced decorated name gives a rough order of the work:

| Bucket | Symbols | Consequence |
| --- | ---: | --- |
| anonymous helpers, string literals | 156 | CRT and string handling; portable |
| `TESFile` itself | 51 | self-recursion and member calls; portable with the class |
| `fnv_0047xxxx` file-local statics | ~40 | file-local state; portable |
| `TESForm` | 6 | the form base class: ownership, vtables, `ClearFormData` |
| `GroupWriter`, `TESFormFileAccess`, `MapView`, `NiTMap`, `NiTPrimitiveArray` | ~20 | engine containers and the form map |

### What the x64 readers already cover

The readers reproduce the format path without carrying the class:

| Reference function | Address | Size | x64 reader |
| --- | --- | ---: | --- |
| `TESFile::ReadTESInfo` | `0x00471400` | 998 | `plugin_header.cpp` |
| `TESFile::ReadChunkHeader` | `0x00472d30` | 290 | `plugin_header.cpp` |
| `TESFile::GetChunkData` | `0x00472890` | 816 | `plugin_header.cpp` |
| `TESFile::ReadFormHeader` | `0x00472bc0` | 361 | `plugin_header.cpp` |
| `TESFile::DecompressCurrentForm` | `0x004740a0` | 949 | `zlib_decode.cpp` |
| `TESFile::IsEndianConversionRequired` | `0x00401680` | 20 | not needed: the host is little-endian |

### What is blocked, and by what

- `LoadForm` `0x00472f60`, `FindForm` `0x004734d0`, `WriteForm` `0x00472e60` allocate and fill `TESForm` objects, so they need the form hierarchy and an x64 ownership model first.
- `ClearTempIDOwner` `0x00473d90`, `RegisterTempFileID` `0x00473f20`, `TESFile_GetFileForTempID` `0x00474060` use a process-global map keyed by FormID and holding `TESFile*`.
- `GetFileForThread` `0x00473ae0`, `ClearThreadSafeFiles` `0x00473a10`, `GetThreadSafeRootFile` `0x00473c70` use a global thread-safe file list with parent links.
- `OpenGroup` `0x00473440`, `CloseGroup` `0x004733a0`, `StartAndEndGroupsForForm` `0x004736c0` keep a group stack in an engine container (`NiTPrimitiveArray`), not a plain vector.

### Leaf functions that could move immediately

These read or write only their own members and take explicit arguments: `GetMasterFileCount` `0x00471850` (20 bytes), `GetIndexCount` `0x00471ad0` (19), `GetIsChecked` `0x00471cd0` (33), `GetOptimizedFile` `0x00471ca0` (33), `GetFileCompileIndex` `0x00473250` (20), `GetTempIDOwner` `0x00473d70` (31), `IsTempIDLoadable` `0x00473d00` (22), `GetHasGroups` `0x00473640` (20), `IsMasterFile` `0x00471c20` (33).

Together they are about 230 bytes and prove almost nothing: each is a member read that the x64 readers already decode from the file header. Porting them first would be ceremony, not progress. The conclusion is the one the classification table already gives: **the blocker is the form hierarchy and ownership, not the file reader.**

## First milestone scope

`x64-port/src/bsa_header.*` and `bsa_archive.cpp` form the current x64 data-reading slice. They parse BSA metadata and use the repository's zlib 1.2.1 sources for compressed-entry support. `main.cpp` is a diagnostic entry point, not a game loop. None of the original `src/` translation units or `include/` ABI layouts are part of this CMake target.
