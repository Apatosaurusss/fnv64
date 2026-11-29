# Plan: fully working x64 Fallout: New Vegas engine

## Target

- First platform: Windows x64.
- Language: C++20, in the separate `engine64/` tree.
- Game data: user's own Fallout: New Vegas 1.4.0.525 install.
- Playable baseline: base game and DLC, standard ESM/ESP/ESL load order, new game, saves, main story, combat, menus, audio, and ordinary data mods.
- Native xNVSE/JIP DLL compatibility is a later project. Those plugins use a 32-bit process ABI and cannot load unchanged into an x64 engine.

## Core rule

Treat the decompile as a behavior and naming reference, not an x64-ready engine. Its 32-bit addresses, layouts, calling conventions, and byte-match build remain unchanged. Implement native x64 systems under `engine64/`.

For each ported behavior, track the relevant original function addresses, data structures, observations, implementation module, and parity status in a port ledger. Never turn an original virtual address into a host pointer by casting or truncating it.

No game executable, assets, or extracted game data go into this repository. Runtime reads the user's installation and writes saves/configuration outside that installation.

## Milestones

### M0 — x64 foundation (started)

- Keep the original decompile untouched.
- Enforce a 64-bit C++20 toolchain in CMake.
- Accept a user-selected Data directory.
- Discover plugin and BSA files; validate Fallout BSA v104 headers.

**Exit gate:** Windows CI builds a PE32+ executable; startup reports a valid install without modifying it. Current branch has the CMake target and discovery/header slice. Build remains unverified.

### M1 — data and archive layer

- Finish BSA v104 indexing, extraction, and zlib decompression.
- Parse ESM/ESP/ESL headers, records, groups, subrecords, master lists, and form IDs.
- Implement load order, master resolution, loose-file precedence, and archive precedence.
- Add bounded reads, overflow checks, malformed-file errors, and a virtual file system.

**Exit gate:** load every base-game and DLC archive/plugin header and record tree; resolve master/form references; compare selected records and asset paths with the original game's observed load results.

### M2 — engine data model

- Implement forms, references, cells, worldspaces, quests, factions, inventory, leveled lists, scripts, and dialogue records.
- Preserve plugin form IDs and resolve IDs through each plugin's master list.
- Separate file-format structs from runtime objects; file layouts do not dictate host pointer size.
- Add a ledger mapping important decompile symbols and addresses to new systems.

**Exit gate:** load the base game and DLC into a typed database; inspect and resolve representative references without losing unknown fields.

### M3 — boot and world slice

- Implement configuration, logging, input, window lifecycle, resource cache, and main menu.
- Load a save or start a new game.
- Stream exterior/interior cells and world references.
- Build one vertical slice: Doc Mitchell's house to Goodsprings, including player movement, interaction, doors, and save/reload.

**Exit gate:** repeatable 30-minute playthrough of this slice; no crash, missing required resources, or broken save/reload.

### M4 — visuals and sound

- Parse NIF/KF models, DDS textures, animation data, materials, and LOD.
- Build a renderer behind a narrow interface; start with a Windows x64 backend and preserve the original look before adding enhancements.
- Implement audio banks, 3D sound, music, voice playback, and subtitles.

**Exit gate:** compare fixed camera scenes, animation clips, and audio cues against the original using the same game data and settings.

### M5 — simulation and gameplay

- Port collision, physics, character movement, animation state, combat, V.A.T.S., inventory, AI, navmesh, time, and weather.
- Use behavior adapters for systems whose original middleware/runtime cannot ship; compare outputs and recorded scenarios.
- Implement script bytecode parsing and the VM before quest logic depends on it.
- Implement quests, dialogue, packages, menus, Pip-Boy, map, and HUD.

**Exit gate:** complete the main quest in a clean profile; cover combat, dialogue, followers, factions, fast travel, death/reload, and representative side quests.

### M6 — saves, DLC, and data mods

- Read and write compatible saves without modifying the source saves.
- Add all DLC content and DLC-specific records/resources.
- Support standard ESM/ESP/ESL plugins, load order, loose assets, and common conflict rules.
- Keep unsupported plugin features explicit in logs.

**Exit gate:** start and finish representative quests from each DLC; round-trip saves; load a compatibility suite of data-only mods.

### M7 — compatibility and release

- Decide whether xNVSE/JIP support means reimplementing selected commands, offering a new x64 plugin API, or both.
- Do not promise binary compatibility for x86 DLL plugins. Each plugin needs an x64 build or a supported compatibility layer.
- Profile startup, cell transitions, draw calls, memory use, and long sessions.
- Package the engine separately from the game. Add crash logs, user-data path selection, settings, upgrades, and rollback.

**Exit gate:** signed-off compatibility matrix, reproducible release build, clean install instructions, full regression runs, and no writes into the game directory.

## Verification strategy

1. **Format checks:** bounded parser tests using small synthetic files and user-owned game files.
2. **Differential checks:** compare plugin load order, resolved form IDs, asset selection, script results, and save state with the original.
3. **Scenario checks:** automate short routes and gameplay actions; compare state snapshots and screenshots.
4. **Long-run checks:** repeated cell transitions, save/load cycles, DLC transitions, and memory-growth monitoring.
5. **x64 checks:** build/run only as a 64-bit process; audit pointer-size assumptions, serialization sizes, handles, alignment, and plugin boundaries.

Passing parser tests does not establish that the game is playable. Each milestone needs its own exit gate.

## Order and staffing

Build data loading first. The world, renderer, and gameplay systems depend on it. After M1/M2, renderer, audio, physics, and script VM can move in parallel behind stable interfaces. Integrate only through reviewed milestones.

This is a multi-system reimplementation, not a compiler conversion. Do not set a release date until M1/M2 produce a measured inventory and vertical-slice estimate.

## Current branch state

The branch contains M0 scaffolding and a BSA v104 header reader. It does not yet extract assets, parse plugin records, render a scene, or run gameplay. No build has been verified.
