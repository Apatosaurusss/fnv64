# x64 port progress

These percentages estimate progress against the full scope of each step. They do not measure source lines or imply a delivery date. Update the percentages only when a milestone has build or runtime evidence. Keep the full scope of each step fixed.

This tracker covers verified work in the local x64 tree. Each percentage describes its own step.

| Step | Estimate | Verified work and remaining scope |
| --- | ---: | --- |
| 1. Separate x64 target | 100% | Built an x64 PE32+ executable and kept the x86 reference build inputs intact. |
| 2. Prove build and startup | 100% | Reproducible launch reads installed GOG data and writes logs. An induced exception produced a valid AMD64 minidump. Its exception stream contained the expected code `0xe0424e56`. |
| 3. Make the data model x64 safe | 50% | Build and runtime evidence refreshed 2026-12-01. The installed GOG sweep decoded 585,375 supported records across ten ESMs with zero rejects (base game 429,310; DLC and add-on ESMs 156,065). Ordered STAT construction processed 9,688 records: 9,667 created, 21 overrides, zero failures/type mismatches, and zero arena bytes left live. Release x64 build succeeds; CTest passes 2/2 and the unit runner passes 850/850. `SaveNumericIdMap` models reference `AddFormID` / `GetFormID`; `resolve_save_numeric_ref` applies `SetNumericID`'s created-ID marker and three-byte encoding. REFR keeps XOWN owner FormIDs and XRNK signed wire values fixed-width; base lookup checks reference-derived TESBoundObject types, and owner/base lookup retains no raw pointers. LTEX `InitItem` uses typed registry lookup for stored grass and texture-set FormIDs, drops unresolved grass, clears an invalid texture-set reference, and updates the TXST specular flag without pointer-valued FormIDs. IPCT `InitItem` resolves texture-set and sound FormIDs through typed lookups, applies texture-set/default decal copy rules from the reference flag, and marks the form initialized. ASPC `InitItem` resolves its five sounds and region by typed FormID lookup, clearing missing or wrong-type links. MESG icon fixup resolves INAM as a BGSMenuIcon through the registry and clears missing or wrong-type IDs. MISC sound fixup resolves looping, pickup, and putdown TESSound IDs and clears missing or wrong-type IDs without storing native pointers. ACTI InitItem reference fixup resolves its script as Script, three TESSound links, and WNAM as TESWaterForm through typed registry lookups, clearing missing or wrong-type IDs. ACTI's RNAM radio-station predicate and its script/destructible/model component initialization remain open. TACT voice-type fixup resolves VNAM as BGSVoiceType and clears missing or wrong-type IDs; this change has compile evidence only. ANIO DATA fixup resolves the idle-animation FormID as TESObjectANIO and clears missing or wrong-type links; model texture-swap initialization remains open. IDLE InitItem fragment normalizes invalid animation-group sections and resolves parent/previous links as TESIdleForm; CTDA conditions remain open. FLOR InitItem fragment resolves SCRI as Script and PFIG as IngredientItem, clearing missing or wrong-type IDs; ACTI/model/destructible work remains open. NOTE now keeps OBND and all InitItem links as FormIDs, resolves owner quests, sound links, topic and NPC_/CREA speaker types, filters missing links and syncs the initialized flag. ALCH direct InitItem references now resolve SCRI, YNAM/ZNAM, ENIT withdrawal-effect and consumption-sound IDs to Script, TESSound and SpellItem; MagicItem effect conditions remain open. Latest TACT/IDLE/FLOR/NOTE/ALCH changes have compile-only evidence. REFR save restore now resolves plugin FormIDs to the active order and decodes supported base flags/scale into a FormID-matched live reference, including `SetScale` rounding/clamping. Extra data, inventory, location, save-created references, and full data-handler integration remain open; no local `.fos` was available for a positive restore run. REFR save writing handles base flags, scale, and header-only state flags; FACT writing emits base flags, packed reaction refs and signed reactions, faction flags, and crime counts in reference order. `TESFaction` now carries the two signed crime counters and applies a remapped save state only to the matching FormID while preserving unrelated flag bits. All assembled change-form writers use tri-state results and reject unknown flags before changing section offsets. The GOG sweep of record readers still has zero rejects. Heap/pool ownership uses pointer-width range checks; heap verifies exact live payload starts, and pools reject interior and duplicate frees. The source now has 97 `tes_*.cpp` reader units; this file count is not treated as port completion. Prior verified work includes 67,282 byte-identical save change-form headers, retail NIF scene/skin decoding and sampling, 64-bit allocator/page handling, and form-load/save codecs. The wider retail sweep and many newly registered readers supersede the earlier 18,122-record / 16-type snapshot. Complete data-handler world loading, complete save restoration and runtime map integration, engine-wide pointer/layout audits, x86 assembly and ABI replacement, and broad ownership/lifetime work remain unfinished. |
| 4. Port libraries and platform interfaces | 5% | Static x64 zlib and Windows diagnostics are exercised. Graphics, audio and video, physics, and native plugin integration remain open. |
| 5. Port a playable vertical slice | 0% | World startup, simulation, rendering, and interaction remain open. |
| 6. Raise the memory ceiling | 17% | Page commit and decommit at a 4 GiB offset passed, and the allocator no longer depends on 32-bit regions or ptr >> 24. Heap block metadata now carries 60-bit payload sizes on x64; tested allocation above 256 MiB. Pool rounding rejects near-SIZE_MAX requests; heap/pool frees now validate pointer-width ranges and exact live blocks, rejecting interior and duplicate frees. Engine-wide allocation sizes (sizeof(T) at every call site), scrap and TLS heap contexts, and memory-pressure checks remain open. |
| 7. Add fixes behind switches | 0% | Regression checks for individual engine fixes remain open. |
| 8. Reach compatibility milestones | 0% | Campaign, DLC, save restoration, and mod compatibility milestones remain open. |

Scratch allocator check: 1 MiB alignment and out-of-order frees passed. The x64 zlib callbacks decoded a retail Fallout - Meshes.bsa entry from 43,749 stored bytes to 93,047 bytes.

2026-12-01 verification commands (from this checkout):

- `cmake --build x64-port/build --config Release --target fnv64_x64 fnv64_x64_tests` — passed with the Visual Studio 2022 x64 generator.
- `ctest --test-dir x64-port/build -C Release --output-on-failure` — last run before TACT/IDLE/FLOR/NOTE/ALCH compile-only updates: 2/2 passed; the same prior full unit run passed 850/850, including FACT crime-state application, FormID-guarded FACT/REFR restore helpers, REFR scale limits, ACTI/ANIO/LTEX/IPCT/ASPC/MESG/MISC typed-reference initialization, REFR save bytes, tri-state save results, and allocator ownership boundaries. NOTE, ALCH and the later reference fragments have build evidence but no current unit run.
- `x64-port/check-gog-forms.ps1` — all ten installed GOG ESMs decoded with zero rejects; ordered STAT load and cleanup checks passed.

The x64 NIF inspector uses pointer storage adapted from the reference BSScrapArray pointer specialization. Tests verify that entries survive capacity growth and that destroying the array returns scratch space. A retail GOG mesh still reports its world transform. This covers the pointer storage path. Original PathBuilder integration and differential verification remain open.

## Verification tools

The port is checked two ways, and neither needs the game to be run.

- `fnv64_x64_tests` (`ctest`) covers the readers and the allocator: BSA headers and 64-bit table bounds, subrecord
  indexing with extended sizes, save change-form headers and packed references, zlib round trips, page
  commit/decommit past 4 GiB, form handles, pools and the general-purpose heap, and the path helpers.
- `x64-port/tests/differential/` builds the reference translation unit with the repository's Visual C++ 2008 SP1 and
  runs the same corpus through it and through the port. Paths currently agree on 160 cases (1,600 lines when each
  primitive is compared separately).

The first differential run corrected a name: `FUN_00eca7f4` is `toupper`, not `tolower`, because `Path_IsRelative`
compares the result against `'A'..'Z'`. Reading it the other way made 40 of 320 lines disagree. Unnamed CRT aliases
and unnamed data tables are the main source of silent misreadings, so both now need a differential run before a port
is trusted.
## Whole-install sweep

On 2026-11-29 every retail file reachable from the installed GOG copy was run through the diagnostic executable: 21 BSA
archives (182,177 entries), 11 plugin headers, 30 saves through both `--inspect-save` and
`--verify-save-change-headers`, and the three largest archives through `--list-bsa`. That is 125 runs; all exited 0, all
`--list-bsa` counts matched their `--check-bsa` counts, and every save reported
`All change-form headers round-tripped byte for byte`.

Two results look like faults and are not:

- `FalloutNV_lang.esp` reports 0 records and 0 masters because the file is a 56-byte stub: a `TES4` header, a `HEDR`
  with zero records, and a `CNAM`. There is no record to count.
- Every master prints `(0 bytes)` because the retail `DATA` subrecord following `MAST` is eight literal zero bytes.

`--check-bsa` also recomputes every stored name hash. Across the same 21 archives that is **182,177 file hashes and
every folder hash, with zero mismatches** — so `bsa_name_hash` agrees with the engine's own values at scale, not only
with the 254-name probe corpus. Together the two checks say: our function matches the original function, and the
original function matches the bytes in the archives.

## Load order

`--load-order <Data directory> [plugins.txt]` resolves the archive order the engine builds before it reads a record:
the INI's `SArchiveList`, then `Update.bsa` when present, then each active plugin's `Data\<stem>*.bsa`. The engine's own
test for the last step is a non-empty master list (`TESDataHandler::CompileFiles`, `0x00463070`), which is why `FalloutNV.esm` never
globs `Fallout*.bsa`, and why a plugin with no masters is skipped.

Against the retail install with the official plugin list the result is all 21 archives in order: the six core archives,
`Update.bsa`, then the ten DLC and four pre-order-pack archives. Precedence is last-loaded-wins, and the 36 paths that
`Update.bsa` and `Fallout - Meshes.bsa` both contain give a direct check: `walllong.nif` resolves to **431,237 bytes**
from `Update.bsa`, not 132,710 from the meshes archive. A DeadMoney sound resolves from `DeadMoney - Sounds.bsa` at its
stored size.

Step 3 reached 20% after the reference path helpers were wired into live archive lookup and read a 93,047-byte retail mesh through a path containing mixed and repeated separators and a dot segment. The x86 and x64 scratch allocator drivers also agreed on preserving live buffers during out-of-order frees, reusing the first allocation after tail rewind, and regrowing committed space. The x86 driver runs the original allocation and release function bodies with OS page calls supplied by the harness. Original PathBuilder integration and full heap parity remain open.

BSA filename hash sweep: all 182,177 stored hashes matched across 21 installed GOG archives. Fallout - Voices1.bsa has 105 trailing NUL bytes in its declared filename table. The reader accepts NUL padding, rejects nonzero trailing bytes, and rejects payloads that overlap archive metadata.
The same sweep matched all 4,584 folder hashes across the 21 archives.

Native FormStore integration indexed 504,740 distinct record IDs from FalloutNV.esm and DeadMoney.esm. For GMST 0x0006de1c it selected DeadMoney.esm at payload offset 0x35b, matching the independent ordered-record scan. The registry owns record headers only. Live TESForm construction and save restoration remain open.

The typed GMST reader decoded all 650 settings across 11 installed GOG plugins: 61 integer, 459 float, and 130 string. The sweep checks plugin payload compatibility. Runtime setting application remains open.

A synthetic version-48 save applied one faction change to retail FACT 0x000ee68a in memory. The saved reaction list replaced 17 base reactions with one while preserving faction flags 0x100. A modded save correctly reported a missing reaction target plugin in the base-only active order.

The faction payload sweep round-tripped all 404 faction changes across 30 local saves, totaling 56,994 identical bytes.

The BSRandom differential check matched all 21,137 rows, including bounded draws, interleaved shared generator calls, signed unit floats, and both angle generators. Both builds also passed the lazy Windows tick seed check. Gameplay callers remain open.

The x64 recursive lock uses atomic owner acquisition and release. It protects the shared BSRandom entry points. Tests verified nested ownership, cross-thread try-lock, and 20,000 protected updates. The RNG differential output remained identical.

Decoded plain NIF nodes now use the original NiPointer template with a native atomic NiRefObject counter. A test retained a node after clearing the scene's owners. Retail GOG mesh inspection verified the same node transform after the ownership change.

The native NIF reader loads BSFadeNode through its reference NiNode binary layout. The retail deathclaw sign mesh reports BSFadeNode as its root. A mixed BSFadeNode/NiNode hierarchy passed the transform and cycle checks.

Retail Billboard check: the GOG Helios laser loop contains 93 supported nodes. Billboard block 1256 loaded with flags 0x9 and its parent chain changed the static world Z from 115.747 to 258.017. Camera-facing updates remain open.

The x64 scene reader keeps NiTriShape model and skin references as 32-bit NIF block IDs. It decodes linked NiTriShapeData into native arrays for positions, normals, tangents, colors, UVs, triangle indices, and shared-normal groups. All ten shapes in the GOG Caravan Pack leather armor decoded. Shape 1 has 1,976 vertices and 3,224 triangles.

The reader pairs NiSkinInstance and BSDismemberSkinInstance bone links with NiSkinData bind transforms, bounds, and vertex weights. It also reads dismember body parts. All ten Caravan Pack armor skins decoded. Shape 1 has 17 bones and 4,189 weights.

The x64 NiSkinPartition reader decodes bone palettes, vertex maps, weights, triangle lists and strips, and local bone indices. All 18 partitions across the ten retail armor skins decoded. A synthetic strip checks index domains and truncation.

The x64 CPU skinning path uses NiSkinData or NiSkinPartition weights to blend positions and normals in skin space. The partition path requires vertex maps and preserves separate output vertices where partitions share a source vertex. Both paths weighted all 4,138 vertices across the ten GOG Caravan Pack armor shapes. The maximum difference between paths was 0.000024 game units at bind pose. Synthetic moved poses cover transform order, implicit and explicit palettes, and shared vertices with different weights. Animation-driven poses remain open.

The KF reader retains sequence timing and track names and matches them by exact name to supported NIF scene objects. The retail radroach FastForward clip matched all 37 targets. The robobrain FastForward clip matched 32 of 55 against its skeleton. Its 23 tread track targets remain unresolved with that file. The matched tracks are ready for interpolator sampling.

The x64 sampler evaluates compressed cubic B-spline transform channels. All 37 tracks from the GOG radroach FastForward clip sampled at mid-clip. The root translation Y moved from about -0.015 to 119.915. A synthetic curve checks signed decoding, an interior knot, endpoint clamping, and invalid handles. Applying sampled transforms to the skeleton and comparing numerical results against the x86 evaluator remain open.

## Scoping documents

Each subsystem the playable slice needs has a document with addresses, sizes, call chains and blockers:

| Document | Covers |
| --- | --- |
| `ROADMAP.md` | the eleven work packages, their inputs, deliverables and acceptance tests |
| `FEASIBILITY.md` | whether the unproven part can be built: probe results and the one genuine wall |
| `ALIASES.md` | the recipe's symbol bindings, which address-only routines are proven, and the probe method |
| `PORTING_MAP.md` | the classification rules and the `TESFile` worked example |
| `ABI_AUDIT.md` | the reference tree's debt and the x64 target's current state |
| `ALLOCATOR.md` | heaps, pools, scrap, locks, TLS, and the `ptr >> 24` pool invariant |
| `FORMS.md` | `TESForm` layout, the 121-entry type table, the 104-case factory, registries, explicit deletion |
| `SAVELOAD.md` | the two-pass change-form load, buffer layouts, payload order, and two gaps in the port's save code |
| `SAVEWRITE.md` | the save-writer buffers, the walk, and the invariants a byte-exact writer must reproduce |
| `SCRIPT.md` | bytecode, the hybrid dispatch and its three static tables, instance layouts, event flags |
| `CONDITIONS.md` | condition evaluation through the command table, magic/effects, and the archetype factory |
| `RENDERER.md` | device creation, the frame chain, the HLSL path, and what is replaceable versus entangled |
| `WORLD.md` | cells, references, the grid, terrain and LOD, navmesh, and where four subsystems meet |
| `UI.md` | tiles, menus, the XML parser, input routing, and why the UI never calls D3D9 directly |
| `ANIMATION.md` | controller/sequence state machine, blending, skinning at draw time, save-visible state |
| `AUDIO.md` | DirectSound device, PCM/Ogg paths, the DirectShow music graph, and Bink video |
| `PHYSICS.md` | Havok 7.1 world, entity integration, step loop, and where the engine-side bytes are |
| `AI.md` | the AI thread loop, combat chain, detection, pathfinding, and the threading surface |
| `CHARACTER.md` | actor/player layouts, actor values, inventory ownership, movement, and the shortest walkable path |
| `QUESTS.md` | quest stages without a story manager, dialogue selection, and the voice path |
| `PLATFORM.md` | the import inventory and the DLL groups a port must answer |
| `METHODS.md` | the verification rules taken from the other ports, and the planted-fault bar |
