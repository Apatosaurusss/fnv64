# x64 engine status

## Goal

Build a separate, playable x64 engine reimplementation that reads files from the user's own Fallout: New Vegas installation. Keep the original decompilation as a 32-bit research reference; do not alter its byte-match sources or distribute game files.

## Current implementation

The `engine64/` subproject has:

- A CMake target that rejects 32-bit toolchains and requires C++20.
- A startup command that accepts `--data <Fallout Data directory>`.
- Data-directory validation for `FalloutNV.esm`.
- Plugin and archive discovery.
- BSA v104 header parsing with checks for signature, version, truncation, and folder-record table bounds.

This is only a bootstrap. It is not playable and does not parse archive entries or plugin records yet. No game assets or executables are included.

## Source scale and constraints

The reference project reconstructs 70,611 functions from the Steam 1.4.0.525 executable and checks that each reproduces the original 32-bit machine code. It builds comparison object files, not a runnable game. Its addresses, object layouts, compiler settings, and calling conventions describe the original 32-bit executable.

A mechanical 64-bit compiler switch would change pointer widths, structure layouts, register use, calling conventions, exception metadata, and code generation. It would break byte-for-byte matching and would not provide the engine, assets, or platform layer needed for a playable replacement.

Initial coarse source scan found 2,988 C/C++ translation units, 2,319 headers, 3,169 files with x86 calling-convention annotations or inline assembly, and about 103,000 matches for 32-bit-looking image-address literals. These are triage counts, not unique defects.

## Next milestones

1. Parse BSA folder/file records and plugin records from the user's data directory.
2. Build typed world, mesh, texture, and audio resource models.
3. Add a renderer and input loop.
4. Implement physics, scripting, saves, quests, menus, and mod compatibility incrementally.
5. Compare behavior against the original game using user-owned files and documented observations.

Every milestone needs its own implementation and behavior checks before the engine can be called playable.