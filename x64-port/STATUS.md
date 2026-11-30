# x64 port progress

These percentages estimate progress against the full scope of each step. They do not measure source lines or imply a delivery date. Update the percentages only when a milestone has build or runtime evidence. Keep the full scope of each step fixed.

This tracker covers verified work in the x64 tree. Step 3 reports completed capabilities because its full scope has no measured denominator.

| Step | Estimate | Verified work and remaining scope |
| --- | ---: | --- |
| 1. Separate x64 target | 100% | Built an x64 PE32+ executable and kept the x86 reference build inputs intact. |
| 2. Prove build and startup | 100% | Reproducible launch reads installed GOG data and writes logs. An induced exception produced a valid AMD64 minidump. Its exception stream contained the expected code `0xe0424e56`. |
| 3. Make the data model x64 safe | In progress | Verified 64-bit file offsets and page operations, retail format readers, 67,282 byte-identical save change-form headers, and change-form lookup by saved FormID. Added rooted plain-NiNode world-transform composition from the reference math; a retail root-node smoke check passes. Composition through other NIF object classes is unsupported. An owned plugin record catalog resolves overrides across a supplied load order and retains source paths and 64-bit payload offsets. The catalog retains each source's master mapping and can read the winning record into owned bytes and indexed subrecords. Selected save changes can be read into owned payloads under a shared byte budget. Typed runtime objects, most layouts, assembly, calling conventions, and save restoration remain open. |
| 4. Port libraries and platform interfaces | 5% | Static x64 zlib and Windows diagnostics are exercised. Graphics, audio and video, physics, and native plugin integration remain open. |
| 5. Port a playable vertical slice | 0% | World startup, simulation, rendering, and interaction remain open. |
| 6. Raise the memory ceiling | 5% | Page commit and decommit at a 4 GiB offset passed. Engine allocator migration and memory pressure checks remain open. |
| 7. Add fixes behind switches | 0% | Regression checks for individual engine fixes remain open. |
| 8. Reach compatibility milestones | 0% | Campaign, DLC, save restoration, and mod compatibility milestones remain open. |

Scratch allocator check: 1 MiB alignment and out-of-order frees passed. The x64 zlib callbacks decoded a retail Fallout - Meshes.bsa entry from 43,749 stored bytes to 93,047 bytes.

## Verification tools

The port is checked two ways, and neither needs the game to be run.

- `fnv64_x64_tests` (`ctest`) covers the readers and the allocator: BSA headers and 64-bit table bounds, subrecord
  indexing with extended sizes, save change-form headers and packed references, zlib round trips, page
  commit/decommit past 4 GiB, form handles, and the path helpers.
- `x64-port/tests/differential/` builds the reference translation unit with the repository's Visual C++ 2008 SP1 and
  runs the same corpus through it and through the port. Paths currently agree on 160 cases (1,600 lines when each
  primitive is compared separately).

The first differential run corrected a name: `FUN_00eca7f4` is `toupper`, not `tolower`, because `Path_IsRelative`
compares the result against `'A'..'Z'`. Reading it the other way made 40 of 320 lines disagree. Unnamed CRT aliases
and unnamed data tables are the main source of silent misreadings, so both now need a differential run before a port
is trusted.
## Loaded form catalog verification

The focused Linux suite passed 36 cases with AddressSanitizer and UndefinedBehaviorSanitizer. Synthetic plugins covered master resolution, override order within and across files, and rejection of incomplete load orders. A separate sparse-file check resolved a record with a payload offset above 4 GiB. The catalog owns metadata and indexes it without loading payloads. The Windows CLI exposes it through `--index-loaded-forms`.

## Owned payload verification

The focused Linux build passed 52 cases with AddressSanitizer and UndefinedBehaviorSanitizer, using the bundled zlib sources and a temporary heap adapter for the Windows allocator. The new fixtures cover compressed winning overrides, stale record headers, and budgeted save payloads in file order. `--inspect-loaded-form <hex-form-id> <plugins-in-order...>` exposes the winning plugin payload's subrecord index. The Windows executable and retail data were subsequently checked as described below.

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

## Windows retail validation

The Windows x64 Release build passed 78 unit cases and both CTest targets, including the virtual pages CLI. The supplied order of 11 installed GOG plugins indexed 629,788 records for 628,464 resolved FormIDs. Inspecting the winning record for FormID 0x7 decoded 1,174 bytes and 47 subrecords.

The archive scanner indexed all 21 installed BSAs and their 182,177 entries. The retail Voices1 filename table has 105 trailing zero bytes. The reader accepts zero padding and rejects nonzero trailing bytes, with a synthetic regression covering both cases.

All 30 installed FalloutNV saves passed change header verification, totaling 457,165 round-tripped headers. A separate read-only probe resolved one selected change reference per save and loaded 30 matching payloads totaling 11,725 bytes. This checks payload retrieval and leaves typed save restoration open.
