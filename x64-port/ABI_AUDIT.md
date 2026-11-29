# x64 ABI and dependency audit

Date: 2026-11-29. Scope: the original reference tree and the separate `x64-port` target.

## Boundary

The original `src/`, `include/`, and `build/units.json` reconstruct the 32-bit Steam 1.4.0.525 executable. Their x86 addresses, field offsets, calling conventions, and assembly are necessary evidence for that executable's behavior and the byte-match build. They are not x64 runtime types. Keep that reference intact; port behavior into new x64-owned types and interfaces under `x64-port/`.

## Reference-tree debt found

Ripgrep source scans over `src/` and `include/` on the date above found:

| Pattern | Matches | Files | Port implication |
| --- | ---: | ---: | --- |
| `reinterpret_cast<int/unsigned int/long/...>(...)` | 925 | 312 | Includes pointer-to-32-bit conversions. Triage each use as a pointer, stable form/object ID, serialized token, or genuine 32-bit value before porting. Pointer values must never be narrowed; persistent identifiers must remain format-sized and must not become raw pointers. |
| `__asm` / `_asm` | 294 | 90 | Includes x86-specific instruction blocks. Reimplement the operation in portable C++ or an x64 intrinsic/assembly shim with a documented contract. |
| x86 calling-convention annotations | 86,110 | 3,164 | Many are declarations and macros. The x64 host ABI differs from x86; rebuild callback and function-pointer interfaces explicitly rather than globally deleting annotations. |
| Interlocked / atomic references | 3,302 | 379 | Audit width, ordering, lifetime and owning heap per field. Windows `long` remains 32-bit on Win64, so changing every counter to 64-bit is not a mechanical fix. |
| Function-pointer cast heuristic | 98 | 12 | Audit target prototype, calling convention, object lifetime, and ownership for each indirect call. |

Counts are textual triage signals, not unique defects: generated variants, declarations, comments, and repeated references are included. Representative high-risk sites include pointer narrowing in `src/bgsencounterzone.cpp`, `src/fallout/magic/activeeffect.cpp`, and `src/fallout/misc/saveload/bgsreconstructformsinallfilesmap.cpp`; assembly appears in `src/bssystemutilities/bsdiscbootsystemutility.cpp` and Havok units. Several reconstructed functions deliberately use `this + 0xNN` and hard-coded vtable indices. Those offsets are reference evidence, not a portable class definition.

Run `python tools/audit_x64.py` to regenerate file-and-line examples for pointer casts, x86 calling conventions, decompiler names, and four-byte manual padding. Use `--json` for the full machine-readable inventory. The scan is deliberately read-only; it does not rewrite the byte-match sources.

## x64 target audit

| Area | Current state |
| --- | --- |
| Data model | BSA metadata uses explicit-width integers. Wire sizes/flags remain 32-bit as specified by BSA; decoded archive positions use `ArchiveOffset` (`uint64_t`). `PluginHeader` uses a 32-bit `FormId`, a 64-bit master-size value, and standard host-owned containers. BSA and TES4 header fields are decoded explicitly in little-endian order, never by reading a host C++ struct. |
| Serialization and saves | BSA reading, read-only TES4 metadata decoding, nested ESM/ESP record indexing, decompression, and bounded subrecord indexing are implemented. An explicit plugin order resolves record IDs through the master list. The read-only version 48 PC save inspector validates the plugin block and FormID table. Full save loading and writing, field semantics, and automatic load-order discovery are pending. |
| Pointer arithmetic | BSA, plugin, and save readers share a checked 64-bit file cursor. Each read stays within the file range captured at open. A sparse plugin fixture verified record reads beyond 4 GiB. |
| Function pointers and calling convention | No game callbacks or reconstructed function pointers are in this target. |
| Assembly | The monitor timestamp operation uses the x64 compiler intrinsic and retains the reference monitor's low 32-bit field. Plugin indexing and BSA reads exercise it in diagnostics. Physics and animation monitor call sites remain in the reference tree. |
| Atomics and ownership | C++ containers and streams own parser data. `VirtualPages` owns an x64 reservation and uses `size_t` for page operations. `PageScratch` aligns offsets and commits pages on demand without casting addresses to integers. The x64 zlib callbacks use one scratch reservation per decode and release it at the end. Engine heap integration and shared engine state are pending. |
| Libraries | The target builds the repository's complete zlib 1.2.1 C source set as a static x64 library and links Windows `DbgHelp` for crash dumps. The other middleware and platform libraries used by the 32-bit reference are not part of this target. |
| Platform interfaces | Filesystem and diagnostics only. There is no renderer, audio backend, input layer, Havok runtime, Gamebryo runtime, or plugin loader yet. |

The NIF/KF inspector uses fixed-width type, size, and root fields. It computes block offsets using the host's buffer size type and reports invalid ranges before accessing the corresponding bytes. Mesh and animation payload interpretation remains pending.

The BSA reader decodes the 32-bit size and flag word into a byte count and a compression state before checking file bounds. It widens the on-disk offset to `ArchiveOffset` for runtime file arithmetic.

Both readers zero the zlib stream before initialization. The reference inflater checks the incoming state pointer, which the bundled `uncompress` function leaves uninitialized.

## Migration order

1. Continue with explicit wire readers and owned x64 runtime types for ESM/ESP and save formats. Keep file IDs, record versions, and serialized pointer-like tokens at the format's specified width; map those IDs to owned objects after decoding.
2. Port leaf algorithms against those new types. Record original function addresses and variant/copy recipe entries as provenance, then compare behavior using game data and known outputs.
3. Replace the original allocator, thread, window, graphics, audio and input seams behind x64 interfaces. Build or replace middleware one subsystem at a time; do not load original 32-bit DLLs into the x64 process.
4. Add a plugin compatibility boundary only if a concrete compatibility goal exists. A 32-bit in-process NVSE plugin cannot share the x64 process ABI; it needs a separately designed out-of-process protocol or a ported plugin.

## External references

- [fnv_decomp](https://github.com/momusdigital/fnv_decomp) remains the strongest local map for symbols, source, original addresses, and 32-bit layouts. Use it as evidence for behavior; preserve its byte-match recipe.
- [nv-rs](https://github.com/slaterain/nv-rs) is a separate Rust engine that runs the game from user-owned files and targets native 64-bit execution. Its data/runtime separation and behavior notes are useful comparison points; do not copy Rust implementation into this C++ target without a deliberate design and license review.
- [fnv-web-recomp](https://github.com/SgtMetz/fnv-web-recomp) lifts the original executable and places Win32, D3D9, DirectSound, and DirectShow behind a platform layer. Its PAL boundaries are useful references. Its guest 32-bit address-space emulation is a different architecture from a native x64 object model.
- [OpenNV](https://github.com/nikamigaming-create/OpenNV) is a C#/Godot reimplementation that directly reads ESM/ESP/BSA data. It is useful for comparing format behavior, not for defining this target's C++ ABI.

- NVForever is a candidate for comparing how a Rust engine separates data and platform services. [NVForever](https://github.com/LootJunkieAzza/NVForever)
- Fallout-NV-MacOS is a candidate for comparing ARM64 platform boundaries. [Fallout-NV-MacOS](https://github.com/thetheoryofR/Fallout-NV-MacOS)

These repositories are independent projects. No external implementation code was copied into this target.

### Heap migration boundaries

- ScrapHeap allocation at 0x00AA54A0 narrows the cursor address before calculating alignment and narrows cursor distances before commit growth. Use a pointer-width alignment calculation and checked size_t offsets. Preserve the allocation and commit growth rules separately from host page rounding.
- ScrapHeap manager initialization at 0x00AA5860 writes fields at hardcoded x86 offsets. Use named fields for the entry array, counters, and lock. Replace the handwritten VirtualAlloc and VirtualFree declarations with the Windows SDK declarations, which take SIZE_T byte counts.
- MemoryHeap page alignment in src/bscore/memoryheap.cpp narrows pFirst before rounding. Use checked pointer-width rounding and keep block metadata separate from disk formats. The OB1 variant supplies a separate BlockIsOk implementation at 0x00AA7B70, so trace the validator separately from the allocation path.

- Archive cross-check: CompressedArchiveFile construction at 0x00afc430 uses MemoryManager::Allocate and embeds inflater state after a 0x38-byte x86 z_stream. It sets allocation callbacks to null. The x64 reader passes the native z_stream and uses thread scratch callbacks, so compressed archive reads demonstrate format decoding but do not establish original ScrapHeap caller parity.
- Original caller candidate: the array constructor in src/unmapped/bssimplearray.cpp at 0x006cf780 selects the supplied allocator or MemoryManager::GetGeneralAllocator at 0x00aa42e0 before Initialize. Trace Initialize and element lifetime before translating this caller. The zlib callback path does not exercise those behaviors.
