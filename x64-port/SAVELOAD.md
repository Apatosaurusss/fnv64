# Save change-form loading

How a save's change-form payload becomes a live object, from `build/units.json` addresses and the reconstructed
source. Two findings at the bottom affect code already in `x64-port/src/save_index.cpp`.

## Flow

`BGSSaveLoadGame::LoadGame` (`0x00847df0`, 3,748 bytes, `src/fallout/misc/saveload/bgssaveloadgame.cpp:2124`) walks
`header.formCount` records twice.

**Pass 1** (`:2185-2256`) builds one `BGSLoadFormBuffer` per record: `LoadHeader` (`0x008644b0`) reads the 9-byte header
and the width-sized payload length; the packed 3-byte FormID is decoded through `BGSNumericIDIndex::GetNumericID`
(`0x00853500`) and `BGSSaveLoadFormIDMap::GetFormID` (`0x00846d20`); the live object comes from `TESForm::GetFormByID`
(`0x004839c0`, map at `0x011c54c0`); `CheckInitialData` (`0x00849d00`) consumes any initial-data block and creates
references through `CreateReference` (`0x0084f8e0`), or the record is deferred. The buffer is queued in
`BGSSaveLoadGame::FormBufferArray` (`+0x24`).

**Pass 2** (`:2263-2327`) re-reads the header, `ReadFormData` (`0x00864540`) loads the payload, `LoadInitialDataForForm`
(`0x0084f330`) applies the initial block, then `form_->LoadGame(current)` (`:2317`) runs the per-type loader. A record
whose form is still absent is parked by `BGSUnloadedFormBuffer::Load` (`0x008662c0`) and replayed later by
`BGSSaveLoadGame::LoadForm` (`0x008495d0`, `:2543`). `InitForms` (`0x008492b0`) then calls the init/finish virtuals.

Every scalar read goes through `BGSLoadGameBuffer::ReadTypedData` (`0x00864820`): copy N bytes, then require a literal
`'|'` (0x7C) separator. Variable counts use `ReadElementCount` (`0x00864a60`), where the first byte's low two bits
select the width and the result is shifted right by two.

## Buffers

`BGSLoadGameBuffer` is `0x10` bytes: vtable, `pBuffer`, `iBufferSize`, `iBufferPosition`. `BGSLoadFormBuffer` is `0x30`:

| Offset | Field |
| --- | --- |
| `+0x10` | `iFormID` |
| `+0x14` | `Header[9]` |
| `+0x20` | `iSize` |
| `+0x24` | `TESForm* pForm` |
| `+0x28` | `iFlags` (`0x01` skip, `0x02` pending, `0x08` reconstructed, `0x10` cell changed) |
| `+0x2c` | `iOldChangeFlags` |

Header: `[0..2]` packed FormID, `[3..6]` change flags, `[7]` bits 0–5 form-type index and bits 6–7 size kind, `[8]`
version. Size kind 3 is rejected (`bgsloadformbuffer.cpp:113-125`), which `x64-port/src/save_index.cpp:227-242` already
matches.

## Dispatch is a virtual call, not a table

`bgssaveloadgame.cpp:2313-2318`:

```cpp
FUN_0084F330(current, form_, current->FUN_00428110());
if (current->GetForm() && !((SaveLoadGameLoadStages*)this)->IsFlag80Set())
{
    form_->FUN_0046a010(true);
    form_->LoadGame(current);
}
```

The saved type field is only a consistency check against the live object (`:2211`, `:2282`). The loader comes from the
object's vtable — `TESObjectREFR::LoadGame` `0x005623d0`, `TESObjectCELL` `0x00555740`, `TESNPC` `0x00609220`,
`BGSEncounterZone` `0x005264a0`.

The 6-bit field is a **compact index**, not `ENUM_FORM_ID`: `GetFormType` (`0x00853640`) maps it through
`DAT_011a2428[field & 0x3f]`, a 55-entry table built by `InitSaveGameFormTypes` (`0x008535e0`). That table is **not in
the tree** — only an `extern` at `bgssaveloadstructs.cpp:114`.

## Payload shape

**`TESObjectREFR`**: an optional initial-data block (types 1–6: exterior/interior cell, reference location, created,
moved; fixed sizes `0x1b`, `0x1f`, `0x22`), then change data in this order (`tesobjectrefr.cpp:37195-37228`):

1. `TESForm::LoadGame` (`0x00484da0`): 4-byte form flags when `changeFlags & 1`.
2. 4-byte float scale when `& 0x10`.
3. Extra-data list (`0x00428150`, 17 KB) when `& (player ? 0xA4061840 : 0xA4021C40)`.
4. Inventory changes (`0x004d4160`) when `& 0x8000020`.
5. A deferred sub-buffer (`QueueSubBuffer` `0x0084a810`) when `& 0x10000000`.
6. Flag-only changes (`& 0x400000`, `& 0x200000`) that consume no bytes.

The x64 change-form writer currently emits the first two REFR payloads: base form flags (`0x1`) and scale (`0x10`), in
this order. It preserves `0x200000` and `0x400000` in the header with no payload, as the reference `SaveGame` does. It
rejects other REFR flags until their extra-data, inventory, and deferred-buffer payloads are represented; this prevents
writing a shorter, invalid form while appearing successful. The two header-only flags' load-time state transitions
remain outside this serializer. `decode_saved_reference_change` reads only base flags and scale; it rejects the other
flags and any trailing payload bytes. `apply_restored_reference` requires the resolved live REFR FormID to match, merges
the reference save mask, and follows `TESObjectREFR::SetScale`'s two-decimal conversion and 0.01–10.0 clamp. This is a
field-level helper, not a complete saved-reference restore or initial-location loader. The
`--restore-save-reference` diagnostic resolves a plugin FormID from the save's plugin order into the supplied active
order, then gathers these supported fields from that form's change records. It rejects save-created references and
records that use unsupported extra-data, inventory, deferred, or header-only flags. No local `.fos` save was available
for a positive end-to-end command run, so this path currently has unit and build evidence only.

**`TESGlobal`** does not override `LoadGame`; globals are restored by `BGSSaveLoadGlobalData::LoadGlobals`
(`0x0084cd40`): `ReadElementCount()`, then per entry a 3-byte FormID and a 4-byte float value.

FACT save output follows the same order as its `LoadGame`: base form flags (`0x1`), reactions (`0x4`), faction flags
(`0x2`), then major/minor crime counts (`0x80000000`). Each field keeps its literal `|` separator, reaction IDs remain
packed 24-bit save references, and the decoder's head insertion means the writer reverses the in-memory list to match
the original wire order.

The x64 `TESFaction` now stores both signed 32-bit crime counters and applies the save mask to form flags while preserving
unrelated bits. `apply_restored_faction` transfers the fully remapped `RestoredFaction` state only to the matching live
type-8 FormID. The full plugin/save load is still a diagnostic path; this helper does not claim whole-game data-handler
integration.

## Blockers

- **Globals**: `g_BGSSaveLoadGame` `0x011ddf38` (0x24c bytes), `TESForm::ms_pFormIDMap` `0x011c54c0`, `g_dataHandler`
  `0x011c3f2c`, `g_TES` `0x011dea10`, `g_thePlayer` `0x011dea3c`.
- **Tables not reconstructed**: `DAT_011a2428` (type index), `DAT_011de360`/`DAT_011de3e0` (inverse map), `DAT_011a2230`
  (initial-data sizes).
- **Vtables**: `BGSLoadFormBuffer` `0x01082028`, `BGSLoadGameBuffer` `0x01082048` are bound; `TESForm`'s is not, and the
  per-type dispatch depends on offset 0 of the live object.
- **32-bit runtime**: `operator new`/`delete`, `__RTDynamicCast` (`0x00ec43fb`) with x86 RTTI descriptors, `/GS` cookie.

## Numeric FormID map status

The reference `BGSSaveLoadFormIDMap::AddFormID` (`0x00846c90`, `src/fallout/misc/saveload/bgssaveloadformidmap.cpp`)
returns a FormID unchanged when `TESDataHandler::FormIDExists` succeeds; otherwise it reuses or allocates an insertion-
order index. `GetFormID` (`0x00846d20`) applies the same direct-ID check, then looks up the inverse map. The constructor
registers FormID zero first. `BGSNumericIDIndex::SetNumericID` (`0x00853570`, `bgssaveloadstructs.cpp`) packs that result
into the three-byte reference and sets `0x800000` when its high byte is `0xFF`.

`x64-port/src/save_index.cpp` models direct-ID and mapped-index behavior in `SaveNumericIdMap`, with `FormIDExists`
supplied explicitly instead of reading a 32-bit global. `resolve_save_numeric_ref` applies the reference's created-ID
marker and returns the low 24-bit header value. Tests cover the zero sentinel, stable repeated IDs, direct FormID
pass-through, inverse lookup, reset and three-byte encoding. This is not yet wired to a live x64 data-handler or full
save-game walk; `resolve_save_ref` remains a separate table-backed diagnostic save helper. Do not treat these tools as
proof of complete save compatibility.

**`SetForm`'s binding remains unreliable.** `units.json` binds it to `0x007037c0`, an address also used by an unrelated
UI function. Per `ALIASES.md`, that is a case for the probe, not for a port.
