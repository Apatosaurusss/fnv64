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

## First milestone scope

`x64-port/src/bsa_header.*` and `bsa_archive.cpp` form the current x64 data-reading slice. They parse BSA metadata and use the repository's zlib 1.2.1 sources for compressed-entry support. `main.cpp` is a diagnostic entry point, not a game loop. None of the original `src/` translation units or `include/` ABI layouts are part of this CMake target.
