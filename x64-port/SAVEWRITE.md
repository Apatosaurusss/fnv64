# Save writing

The mirror of `SAVELOAD.md`. Same format, opposite direction.

## Buffers

| Class | Size | Fields |
| --- | ---: | --- |
| `BGSSaveGameBuffer` | 0x14 | vtable (0x01082324), buffer, size, position, debug overhead |
| `BGSSaveFormBuffer` | 0x24 | the above plus the 9-byte header, `pForm`, and the payload |

Write primitives are the `Save*` family, and every scalar is followed by a literal `|` (0x7C) unless the caller says
otherwise:

| Purpose | Function | Address |
| --- | --- | ---: |
| raw copy + separator | `BGSSaveGameBuffer::SaveData` | `0x00865ce0` |
| 3-byte packed FormID | `SerializeFormData` | `0x00865db0` |
| variable count | `SaveVariableSizedValue` | `0x00865f60` |
| string | `SaveString` | `0x00865e70` |
| form record | `BGSSaveFormBuffer::Save` | `0x00865a30` |

Counts use the same width encoding as reading: `< 0x40` one byte, `< 0x4000` two with `|1`, `< 0x40000000` four with
`|2`, low two bits carrying the width.

## The walk

`BGSSaveLoadManager::SaveGame` (`0x008503b0`) writes the header block (magic `FO3SAVEGAME`, metadata, screenshot
pixels), then `BGSSaveLoadGame::SaveGame` (`0x00847850`):

1. one version byte `0x1b` (27);
2. the plugin block — `u32` size, then `u8` count + `|`, then each `u16` length + `|` + name + `|`;
3. a **110-byte location header written as a placeholder**, rewritten in place at the end with absolute offsets;
4. global data types 0–11;
5. the change forms;
6. final global data (type 1000);
7. two FormID maps — the form table and the worldspace table;
8. the history block.

Per form: `InitFormEntry` fills the 9-byte header, `SetForm`, then **two virtual calls** — a pre-save check pass
(`TESObjectREFR::CheckSaveGame`, which can strip change flags) and the per-type `SaveGame` — with initial-data written
between them. The saved type nibble is only a consistency field; dispatch is the object's vtable.

## Invariants a writer must reproduce

1. **The change-form section is not compressed.** zlib is used for plugin records only.
2. **Order is hash order, not sorted.** Change forms follow the 5,039-bucket `NiTPointerMap` walk, and FormID table
   indices are assigned in **first-reference order** (record id, then initial-data ids, then ids inside the payload).
   This is the hardest invariant for a byte-exact writer.
3. **Payload length includes every `|` separator** — it is the buffer position, not the sum of field widths.
4. **Packed FormIDs are big-endian 24-bit**, with `0x800000` marking a save-created id.
5. **The type byte is a compact index** (bits 0–5) with the size kind above it — the 55-entry mapping, which is now in
   `save_form_type.hpp`; the writer needs its inverse, `from_enum`.
6. **Version fields differ**: header version `0x30` (48), record version `0x1b` (27), and the format's minor constant
   `0x7d` (125) at `TESSaveLoadGame+0x75`. They are not interchangeable.
7. **Version gates are mostly dormant.** With native record version 27, the `>= 42 / 65 / 72` branches (hit-effect lists,
   effect flags) are all false; the legacy shape is the only one FNV writes.

## Blockers

Writing a save **from a live session** needs runtime state that no static analysis supplies: which forms are in the
change map, their change flags, reference placement, per-form payloads, global-data snapshots, player metadata and the
screenshot. Several `GetSaveSize` implementations walk live lists, so sizes cannot be computed without that state.

## What this means for feasibility

A writer can still be **proven** without a running game, by re-emission: parse a retail save, rebuild every structure,
and compare bytes. That is exactly how the BSA writer was validated in the sibling project, and our save reader is
already strict enough to anchor it (all 30 retail saves round-trip their change-form headers).

Two things make it tractable now:

- `save_form_type.hpp` supplies the compact type mapping that the survey called missing; the inverse is `from_enum`.
- The reader already tracks every offset the writer must emit, including the 110-byte header fields.

The change-form writer now emits the REFR base-form flags (0x1) and scale (0x10) in the reference order, including the
little-endian float bits and each `|` terminator. It preserves `0x200000` and `0x400000` as header-only flags because
the reference writes no payload for them. FACT writing follows `TESFaction::SaveGame` (`0x005fd690`) and
`TESReactionForm::SaveGame` (`0x0048c9d0`): base flags, insertion-ordered reaction entries, faction flags, then the two
crime counts. It uses the decoded packed FormIDs and signed 32-bit reaction values and retains a requested count width.
The per-type API distinguishes `Written`, `Omitted`, and `Unsupported`; unknown or mismatched flags cannot be mistaken
for an unchanged form. REFR remains partial; the writer is not a full live-session save implementation.

The ACTI/LIGH/MISC/STAT writers now also refuse unknown change bits. The assembler checks each type's known mask and
returns an error before changing the location block, rather than masking bits out of the saved header.

So the order of work is: a **re-emitter** that reproduces existing saves byte for byte; then, once the engine has a live
form registry, the same writer can serialise a session. The first is a testable milestone; the second needs the game.
