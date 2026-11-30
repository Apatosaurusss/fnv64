# Roadmap: from scoping to a playable slice

The scoping documents describe each subsystem; this orders them into work packages. Each package states its inputs,
deliverable, and how it is accepted — a package is not done because code exists, but because a named test or piece of
retail evidence passes.

## Rules that apply to every package

1. The reference translation unit stays; a port never replaces the comparison that justified it (`METHODS.md`).
2. Anything with an unnamed alias or an address-only table gets a probe first (`ALIASES.md`, `tests/probe`).
3. Every port gets a corpus and at least one planted fault that the corpus catches.
4. Tables read out of the image carry provenance and are cross-checked by meaning, not just by number.

## WP1 — Form model and ownership (blocks everything)

**Inputs**: `FORMS.md`, `form_type.hpp`, `form_flags.hpp`, `form_store.hpp`, `save_form_type.hpp`.

**Deliverable**: the decision and code for how x64 owns forms, plus the type-tagged registry wired to the factory table.

The decision (settled 2026-11-30): **hybrid — mirror the engine for identity and lifetime, own the storage in an x64
arena.** The reasons:

- the save format and every reference in the tree assume the engine's rules: `iFormID` is 32 bits, an override is keyed
  by FormID, deletion is caller-driven, and `~TESForm` unregisters nothing. An owning store that decided lifetime by
  handle would change what a save round trip means;
- the engine's registries are lookup indexes, not owners, so there is nothing to gain by making the port's registry own
  anything;
- the one thing the engine cannot give us — a form address that survives above 4 GiB — is the allocator's business, and
  the allocator is already ported (`src/fixed_pool.*`, `src/heap_arena.*`). A type-erased arena that allocates
  `sizeof(T)` through that path and runs the virtual destructor preserves the engine's sequence in a different address
  space;
- swapping the arena later does not touch callers, whereas swapping the identity rules would touch every loader.

So: `FormStore` stays the index; `FormBase` carries the engine's fields and a virtual destructor; `FormArena` allocates
and destroys through `PooledAllocator`; and `FormRegistry` performs the engine's sequence (unregister by
`SetFormID(0)`, remove from the index, run the destructor, free). The options that were considered, for the record:

- **mirror the engine** — registry indexes, deletion explicit (`SetFormID(0)` → remove → deleting destructor → free);
- **owning store** — `FormStore`/arena owns forms, handles are the only references;
- **hybrid** — owning store for base forms, explicit deletion for references, matching how the save loader behaves.

**Accept**: a test that deletes a form the way the save loader does (`TESSaveLoadGame::DeleteForm`: `SetFormID(0)`,
unregister, deferred free) and finds it gone from the registry and from `ids()`, with the object still readable until
the queue is flushed; a test that an override from a later plugin keeps the same handle **and the same address**, is
cleared and reloaded, and appends the source file.

**Note (2026-11-30)**: the earlier wording said "extra type 0xD" deleted a form. It does not — extra-data type `0x0D`
is `ExtraScript`. The save loader's deletion is `TESSaveLoadGame::DeleteForm` (`0x0085a2e0`), and an override is an
in-place `ClearData`/`InitializeComponent` plus `LoadForm` on the existing object, not a replacement.

**State**: `FormBase`, `FormArena` and `FormRegistry` implement both accept criteria (`src/form_base.hpp`,
`src/form_arena.*`, `src/form_registry.*`), including the deferred deletion queue. What is missing is the type-specific
half: `ClearData`, `InitializeComponent` and `LoadForm` per form type, which is WP4.

**Risk**: the choice is observable through save loading, so it cannot be changed later without touching saves.

## WP2 — Allocator and synchronisation

**Inputs**: `ALLOCATOR.md`.

**Deliverable**: x64 replacements for `AbstractHeap`/`MemoryHeap`/`MemoryPool`/`ScrapHeap` behaviour and the two lock
types, behind the same contracts.

**Accept**: page-commit behaviour above 4 GiB already passes; add pool allocation/release, free-list coalescing,
`Return half the committed tail`, `Bdlb`-style re-entrancy, and a 24-hour soak that shows no growth. The `ptr >> 24`
invariant must be replaced explicitly, not silently dropped.

**Risk**: allocation sizes are passed from `sizeof(T)` everywhere; changing layout changes every call.

**State**: the pool path exists (`src/fixed_pool.*`) with the 37 specs read from `SpecifyPools` (`0x00866770`) and the
engine's rounding rule; page-at-a-time commit, an intrusive free list, and `size_of` by ownership instead of
`ptr >> 24`. The heap behind it exists too (`src/heap_arena.*`): split, coalesce, commit on growth, and the free tail
returned with its pages. Remaining: `MemoryPool::FreePage`, the scrap-heap cache, TLS heap selection and
`ProcessMemoryProblem`.

## WP3 — File layer and VFS

**Inputs**: `PLATFORM.md`, the existing readers.

**Deliverable**: the engine's own file layer (`archive.cpp`, 38 KB, 114 functions) or a compatible VFS on top of the
readers: archive precedence, loose-file override, case-insensitive lookup by hash.

**Accept**: every retail archive resolves by path and by hash; a loose file shadows its BSA entry; the 21-archive sweep
still passes.

**State**: the VFS (`src/vfs.*`) and load order (`src/load_order.*`) exist. Loose files shadow archive entries, later
archives shadow earlier ones, lookup goes through the stored name hash, and the 21 retail archives resolve from the INI
and plugin list in the engine's order, so `Update.bsa` shadows `Fallout - Meshes.bsa` where the two overlap. Remaining:
the engine-side `ArchiveManager` cache and lock, and `ArchiveInvalidation.txt` handling.

## WP4 — Plugin loading and form construction

**Inputs**: `FORMS.md`, `SAVELOAD.md`, `script_commands.hpp`.

**Deliverable**: the 104-case factory and `ConstructObject` semantics over the x64 form model, including the `GMST`
carve-out and the editor-ID map.

**Accept**: `FalloutNV.esm` loads into the registry with the record counts the reader already reports (542,016 records);
`GMST` forms land in the game-setting collection, not the form table; a plugin that overrides an id replaces it.

## WP5 — First cell

**Inputs**: `WORLD.md`.

**Deliverable**: a cell object with a reference list, the grid, and reference placement — no rendering yet.

**Accept**: a named cell from `FalloutNV.esm` loads with its references and their positions/rotations, matching the
reader's record data; unload removes them.

**Risk**: this is where four subsystems meet, which is why it comes after WP1–WP4.

## WP6 — Renderer

**Inputs**: `RENDERER.md`.

**Deliverable**: a D3D9-shaped backend (real D3D9, or D3D9On12/vkd3d) behind the engine's wrapper layer, so the ~700
direct device call sites keep working.

**Accept**: a triangle from engine data on screen; then one cell's static geometry with the engine's own shader files.

## WP7 — Animation runtime

**Inputs**: `ANIMATION.md`, `nif_index` track decoding.

**Deliverable**: controller manager/sequence state machine, blend normalisation, controller→interpolator→`m_kLocal`
apply pass on one clock.

**Accept**: a KF clip drives a NIF node identically to the sampled channels already tested; the 20-byte
`BSAnimGroupSequence` save record round-trips.

## WP8 — Script VM

**Inputs**: `SCRIPT.md`, `script_commands.hpp`, `script_tables.hpp`.

**Deliverable**: bytecode decode, the three tables wired to native command implementations, event-flag delivery.

**Accept**: a compiled SCPT record from `FalloutNV.esm` runs its `BEGIN GameMode` block; `GetStage` returns the quest
stage the record data says.

## WP9 — Audio, WP10 — Physics, WP11 — Save writing

Deferred by dependency: audio is independent (can be done any time after WP2), physics needs WP5, and save writing
needs WP1 and WP4 to have stable identity and ownership.

## Definition of done for the slice

Load `FalloutNV.esm`, load one exterior cell, render its static geometry with its own shaders, walk the player through
it at a steady frame rate, with saves loading. Everything else — quests, combat, DLC, script extenders — is breadth on
top of that.
