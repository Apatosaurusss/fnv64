# Separate x64 port target

See the [eight-step progress tracker](STATUS.md) for current estimates and verification.

`fnv64_x64` is a separate native x64 executable target. The repository's existing `build/units.json` recipe and 32-bit byte-match source tree remain the reference and are not linked into this target. The first executable reads the installed game's `Data` directory and indexes BSA archives; it does not contain or copy game assets.

## Build on Windows

Install Visual Studio 2022 Build Tools with **Desktop development with C++**, the Windows 10/11 SDK, and CMake. Open a Developer PowerShell (or run `VsDevCmd.bat -arch=x64`) and from the repository root run:

```powershell
cmake -S x64-port -B x64-port/build -A x64
cmake --build x64-port/build --config Release
```

The compiler and linker are MSVC's x64 `cl.exe` and `link.exe`. CMake rejects a 32-bit generator configuration. The executable is `x64-port/build/Release/fnv64_x64.exe`.

## Reproducible launch and diagnostics

The launcher scans the Data directory, loads settings from `FalloutNV.esm` when present, then indexes the first BSA archive it finds. It appends the exact launch and results under the repository's ignored `logs/` directory:

```powershell
./x64-port/launch.ps1
./x64-port/launch.ps1 -DataDir 'D:\GOG Games\Fallout New Vegas\Data'
```

`logs/launch.log` records commands and timestamps, `logs/console.log` captures output, and `logs/fnv64.log` records application startup and results. An unhandled Windows exception writes a minidump to `logs/crashes/`. These logs and dumps are local runtime artifacts and are ignored by Git. The launcher uses the installed GOG data in place; it never copies it into the repository.

Run `x64-port/build/Release/fnv64_x64.exe --check-crash-dump` from the repository root to exercise the minidump path. The process deliberately exits with exception code `0xe0424e56` and prints the dump path before raising it.

For direct archive inspection, use `fnv64_x64.exe --inspect-bsa <archive.bsa>`, `--check-bsa <archive.bsa>`, `--list-bsa <archive.bsa>`, or `--read-bsa-entry <archive.bsa> <entry-path>`.

Use `fnv64_x64.exe --inspect-nif-entry <archive.bsa> <entry-path> [decimal-node-block|--nodes]` to index the block types, ranges, and root references of a NIF mesh or KF animation. This reader supports little-endian Gamebryo 20.2.0.7 with user version 11 and Bethesda versions 21–102. For Bethesda versions 28–34, it checks `NiNode`, `BSFadeNode`, `NiSwitchNode`, `NiBillboardNode`, and `NiSortAdjustNode` links, reads `NiTriShape` model and skin block references, decodes linked `NiTriShapeData`, `NiSkinInstance`, `BSDismemberSkinInstance`, `NiSkinData`, and `NiSkinPartition` when a shape is selected, and validates `NiControllerSequence` track references. Use `--nodes` to list supported scene objects, or give a block index to print its type chain and transforms; world composition follows the reference `NiTransform` math and inherits parent transforms when flag bit 9 is set. It rejects cycles and ambiguous parents. For a selected skinned shape, the reader reports CPU deformation of the scene pose using available NiSkinData weights or mapped NiSkinPartition weights. When both are available, it prints the maximum position difference. If the chain does not reach a file root, only the local transform is available. It does not compose through other NIF object classes. [NIF format schema](https://github.com/niftools/nifxml/blob/develop/nif.xml)

Use `--inspect-nif-entry <archive.bsa> <animation.kf> --tracks [target-mesh.nif]` to show sequence timing, interpolator types, and target names. Give a mesh or skeleton entry from the same archive to match an external KF by exact name. Omit the mesh to inspect animation embedded in a NIF.

Use `--inspect-nif-entry <archive.bsa> <animation.kf> --sample-spline <block> <time>` to evaluate a compressed transform interpolator at a time in seconds. The command prints the available translation, quaternion, and scale channels.

Use `fnv64_x64.exe --inspect-plugin <plugin>` to read TES4 metadata and `fnv64_x64.exe --index-plugin <plugin> [hex-form-id]` to count records and groups or locate records by file-local FormID. The index reports stored payload sizes and offsets. FormIDs retain the plugin's own master numbering.

Use `fnv64_x64.exe --read-plugin-record <plugin> <hex-form-id>` to report the decoded length and list subrecord tags, sizes, and offsets. The command handles compressed records in memory.

Use `fnv64_x64.exe --check-ported-forms <plugin>` to construct each record whose form type has a registered x64 data model. Unsupported types are skipped; supported records that fail decoding are reported by type and FormID.

Run `./x64-port/check-gog-forms.ps1` to repeat the decoder sweep on all ten installed GOG ESMs, then load STAT records in master order to check real DLC FormID remapping and in-place overrides. Pass `-DataDir` or `-ExePath` to use another installed game or build output.

Use `fnv64_x64.exe --resolve-plugin-form <hex-form-id> <plugins-in-order...>` to translate a record ID from the last plugin into the supplied order. Put the base game first and each master before its dependents. The command checks dependency names and resolves the ID without loading record payloads.

Use `fnv64_x64.exe --find-loaded-form <hex-form-id> <plugins-in-order...>` to list matching records for an ID in that order. The final match is marked as the winner. The command reports record locations and leaves payloads on disk.

Use `fnv64_x64.exe --index-loaded-forms <hex-form-id> <plugins-in-order...>` to build a native registry of winning record headers for that order. It reports the number of distinct resolved IDs and decodes the requested winner's payload. For GMST records, it prints the typed value.

Use `--check-plugin-settings <plugin>` to check every GMST payload in one plugin, or `--find-loaded-setting <key> <plugins-in-order...>` to query the final typed setting value and the plugin that supplied it.

Use `fnv64_x64.exe --inspect-save <save.fos> [decimal-table-index]` to inspect a version 48 PC save with the 64-byte language field. It reports the plugin count, FormID table offset and count, and optionally a single FormID by zero-based index. See the [save format research](https://github.com/nrnelson/fnv-save-explorer#the-fos-format-validated-against-real-new-vegas-saves).

Use `fnv64_x64.exe --index-save-changes <save.fos>` to walk declared change forms and check that their headers and payload ranges fill the section. It reports the number of records and total payload bytes. Payload fields remain opaque.

Use `fnv64_x64.exe --verify-save-change-headers <save.fos>` to re-encode each header in memory and compare it against the original bytes, including its stored length field width.

Use `fnv64_x64.exe --find-save-changes <save.fos> <hex-form-id>` to find change-form payload ranges in the save's plugin order. The lookup uses the saved FormID table and handles inline created IDs.

Use `fnv64_x64.exe --remap-save-form <save.fos> <hex-form-id> <active-plugin-names...>` to map a full FormID from the save into a supplied order of plugin filenames. The command preserves IDs created in the save and reports a missing plugin as an error.

Use `--pack-save-ref <hex-map-value>` to encode a one-based table index, null, or a created FormID into three bytes. Use `--resolve-save-ref <save.fos> <hex-reference>` to resolve those bytes in the save's plugin order. The inspector resolves the saved table directly. Live lookups in the original engine can also consult its form registry.

Use `--find-save-ref-record <save.fos> <hex-reference> <plugins-in-order...>` to resolve a packed save reference and find its winning plugin record in an explicitly supplied active order. Null and save-created references have no plugin record.

Use `--read-save-changes <save.fos> <hex-form-id> [active-plugin-names...]` to inspect saved change payloads. For faction changes, it decodes the supported fields and resolves reaction targets. If you supply an active plugin order, it also remaps the targets into that order.

Use `--restore-save-faction <save.fos> <hex-form-id> <plugins-in-order...>` to apply supported faction changes to the winning plugin faction's in-memory state. It requires the active order to include plugins referenced by the faction's saved reaction targets.
Use `--restore-save-reference <save.fos> <hex-form-id> <plugins-in-order...>` to remap a saved reference FormID and decode its supported base-flag/scale changes. Extra-data, inventory, location and deferred blocks remain unsupported and cause an explicit error.

Use `--verify-save-factions <save.fos>` to decode and re-encode every faction change in memory and compare it with the original bytes.

Use `--check-virtual-pages` to check the x64 page allocator. It reserves slightly over 4 GiB of virtual address space and commits only two pages. It checks that the high page can be decommitted and recommitted without affecting the low page.

## What the first target establishes

The target builds and starts on x64 and reads BSA files, TES4 metadata, and ESM/ESP record indexes from the installed game. The plugin model uses 32-bit FormIDs, 64-bit file offsets and master sizes, and host-owned containers. Save compatibility still requires a separate reader and writer and a round trip against original saves.

Before importing more game code, use [PORTING_MAP.md](PORTING_MAP.md) to classify each function and data dependency and [ABI_AUDIT.md](ABI_AUDIT.md) for the current risk inventory. Do not pick one file per class name or collapse similarly named variants without tracing the build recipe and their actual definitions.
