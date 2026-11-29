# x64 porting status

## Current status

This branch is a preparation point. It does not yet contain an x64 build of Fallout: New Vegas.

The upstream project reconstructs the Steam 1.4.0.525 executable function by function and checks that each function reproduces the original 32-bit machine code. It explicitly produces comparison object files, not a runnable game. Its addresses, object layouts, compiler settings, and calling conventions describe the original 32-bit executable.

A mechanical switch to a 64-bit compiler would change pointer widths, structure layouts, register use, calling conventions, exception metadata, and code generation. It would invalidate the project's byte-for-byte comparison and would not supply the engine, assets, or platform layer needed for a playable replacement.

## Initial source inventory

A coarse scan of the current source tree found:

- 2,988 C/C++ translation units under `src/`
- 2,319 C/C++ headers under `include/`
- 3,169 files containing x86 calling-convention annotations or inline assembly
- about 103,000 source matches for 32-bit-looking image-address literals
- about 87,000 matches for a broad pattern combining calling conventions, assembly, and integer/pointer casts

These are triage counts, not counts of unique defects. Many literals are intentional executable addresses, and the broad pattern includes harmless occurrences. Each site needs classification before changing it.

## Required decisions before implementation

Choose the intended deliverable:

1. **64-bit executable/game port.** This needs a separately designed executable, runtime, platform layer, asset-loading path, and a large reimplementation effort. The decompilation alone is not a complete runnable engine.
2. **64-bit analysis/build of the reconstructed code.** This can compile selected components for x64, but it will not match or run the original executable. It needs a separate build target and explicit handling for original addresses and binary layouts.
3. **64-bit plugin or tooling.** This has a much smaller scope; identify the host (for example, a 64-bit xNVSE-compatible runtime) and the specific feature or module.

## Safe migration sequence

1. Keep the original x86 reconstruction and its matching build unchanged.
2. Add a separate x64 target and classify address, ABI, inline-assembly, and layout assumptions by module.
3. Replace fixed-width address casts and compiler-specific assembly only where a module's intended x64 behavior is defined.
4. Rebuild one isolated subsystem at a time with layout and behavior checks.
5. Integrate modules only after their external engine/runtime dependencies are available.

No source files have been converted yet.