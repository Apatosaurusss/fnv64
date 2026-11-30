# TESForm: layout, dispatch, ownership

Facts from `build/units.json` addresses, `include/`, and the reconstructed source. This is the subsystem the
`TESFile` map called the blocker: everything that owns or looks up a form depends on it.

## Layout

`include/TESForm.h:19` records the PDB shape: **size `0x18`**, bases `BaseFormComponent`, 4 members.

| Offset | Size | Field |
| --- | ---: | --- |
| `+0x00` | 4 | vptr (`BaseFormComponent`, itself 4 bytes with 4 virtuals) |
| `+0x04` | 1 | `cFormType` |
| `+0x05` | 3 | padding |
| `+0x08` | 4 | `iFormFlags` |
| `+0x0c` | 4 | `iFormID` |
| `+0x10` | 4 | `m_kSourceFiles[0]` — non-owning `TESFile*` |
| `+0x14` | 4 | `m_kSourceFiles[1]` |

**There is no per-form refcount.** A global counter `DAT_011c54bc` (`0x011c54bc`) counts live forms: the constructor
increments it, the destructor decrements, and at zero `ReleaseFormDataStructures` (`0x00483b80`) frees the three
registries.

## Type identity

The type is a single byte at `+0x04`, `0..120` (`include/ENUM_FORM_ID.h`). Record signatures are matched by a
**121-entry table** at `DAT_01187000` (`0x01187000`), each entry 12 bytes: index byte, fourcc string pointer, packed
fourcc. `FindFormEnumIndex` (`0x00486890`) linear-scans the packed field with a one-entry cache; `TESFile::FindForm`
uses the reverse direction.

Creation is `TESDataHandler::CreateFormOfType` (`0x00465110`, 9,832 bytes): **104 `case` labels, 104 distinct
`new T`**. `TESDataHandler::ConstructObject` (`0x00467bd0`) handles cells, landscapes, worldspaces, topics and navmeshes
directly, and `GMST` (type 3) is special-cased before the factory — a `GMST` is a `Setting` (`0xc` bytes) in
`GameSettingCollection`, **not** a `TESForm`.

Dispatch during file load is therefore: packed fourcc → enum index → `switch` in the factory.

## Allocation

Every form is an ordinary `new T`; there is no placement-new path and no form-specific allocator.

- `operator new` = `0x00401000` (`FormHeap_Allocate`) → `MemoryManager::Allocate` (`0x00aa3e40`).
- `operator delete` = `0x00401030` → `MemoryManager::Deallocate` (`0x00aa4060`).
- The size passed is the compile-time `sizeof(T)`.

Selected sizes (build-time, not PDB): `TESForm 0x18`, `TESBoundObject 0x30`, `TESObjectREFR 0x68`,
`TESGlobal 0x28`, `TESObjectCELL 0xe0`, `TESWorldSpace 0xec`, `TESNPC 0x20c`, `TESObjectWEAP 0x388`,
`TESObjectARMO 0x190`, `TESRace 0x524`.

**Unresolved discrepancy**: `include/TESObject.h:12` says size `0x18` (and `modelloader.cpp:314` asserts it), but the
PDB records `0x24` with 3 members and two other units assert `0x24`. The extra 12 bytes are unmodelled; the reference
count API (`AcquireReference`, `DecRef`, `GetRefCount` in `TESObject.h:32-47`) is **declared but not implemented
anywhere in the tree**. That is the one place a form refcount would live, and it is not reconstructed.

## Ownership

- **Registries are lookup indexes, not owners.** `~TESForm` does not unregister anything; removal is caller-driven.
- **Explicit deletion is a sequence**: `SetFormID(0)` → `RemoveFromDataStructures` (`0x00483c70`, removes from
  `ms_pFormIDMap` and the linear `ms_pAllForms`) → virtual deleting destructor → `Deallocate`. `BGSSaveLoadGame::DeleteForm`
  (`0x0084a9f0`) just calls the virtual `Delete(1)`.
- **Static forms** are held in `TESDataHandler` typed lists and `pObjectList`.
- **References** are not in `pObjectList`; they are added to their parent cell with `TESObjectCELL::AddReference`, which is
  raw-list containment. `RemoveReference` removes without deleting.
- **Process lists** hold separate raw pointers to actor/projectile references.

### Registries

| Registry | Address | Type | Lookup |
| --- | --- | --- | --- |
| `ms_pFormIDMap` | `0x011c54c0` | `NiTPointerMap<uint, TESForm*>`, hash `0x2008d` | `GetFormByID` `0x004839c0` |
| `ms_pAllForms` | `0x011c54c4` | `NiTLargePrimitiveArray<TESForm*>` | linear scan |
| `ms_pEditorIDMap` | `0x011c54c8` | `BSTCaseInsensitiveStringMap<TESForm*>`, hash `0xfa1` | `LookupFormByEditorID` `0x00483a00` |

All three are lazily created by `InitializeFormIDMap` (`0x00483a50`) and freed when the live count reaches zero.

## What an x64 design must preserve

Format and semantics:

- `iFormID` stays 32-bit; the high byte is the owning master's compile index; reserved range `1..0x7ff`.
- The type is one byte `0..120`, and the 121-entry table's order and fourcc values are part of the format.
- `GMST` keeps routing to `GameSettingCollection`, never to the form factory.
- `iFormFlags` stays 32-bit with the documented bits; the save/load masks are `0x00912860` for references and
  `0x40000c20` for others.
- The static-form / reference split (data handler lists versus parent-cell containment) is semantic.

Free to change:

- `sizeof(TESForm)` and every derived size, and all offsets after the first pointer.
- Absolute vtable and RTTI addresses; registry bucket counts; the container types, provided lookup semantics survive.
- The `sizeof(T)` arguments themselves.

## Consequence for the port

The x64 form model needs four decisions, and the survey supplies the constraints for each:

1. **Type dispatch**: a table-driven factory over the 121-entry mapping, with `GMST` carved out.
2. **Ownership**: whether to keep the engine's "registries index, deletion is explicit" model or move to an owning
   store. The engine's model is observable through the save loader, which deletes forms explicitly.
3. **The missing refcount**: `TESObject`'s `AcquireReference`/`DecRef` exist as declarations only. Either reconstruct
   them (0x24 layout with 12 unmodelled bytes) or replace them with an explicit owner.
4. **Registry key width**: `FormID` stays 32-bit, but `TESForm*` becomes 64-bit, so `NiTPointerMap` cannot be carried.

`FormStore` (`x64-port/src/form_store.*`) already provides the third piece of machinery: 32-bit handles instead of raw
pointers, with generation-checked slot reuse. What it lacks is the type tag and the ownership policy.

## The ownership decision (settled 2026-11-30)

**Hybrid: mirror the engine's identity and lifetime, own the storage in the x64 allocator.**

- `FormStore` is the lookup index and never owns anything, exactly as `ms_pFormIDMap` and `ms_pAllForms` do not.
- `FormBase` is the engine's field set (32-bit `iFormID`, type byte, flag word, two source-file slots) plus a virtual
  destructor; it is 64-bit-safe and carries no vtable address.
- `FormArena` allocates `sizeof(T)` through `PooledAllocator` — the engine's own pool/heap routing — constructs in
  place, and on destruction runs the virtual destructor and returns the block.
- `FormRegistry` performs the engine's sequence on delete: `SetFormID(0)`, remove from the index, run the destructor,
  free. Nothing is freed because a handle was dropped.

Why not the alternatives: an owning store would make a handle the only reference and change the meaning of a save
round trip, since the format and every caller assume a FormID key and explicit deletion; and mirroring outright would
have to keep x86 addresses, which is the one thing a 64-bit port cannot do. The arena is the swap point — it can be
replaced without touching a caller, whereas the identity rules cannot.

Two engine behaviours the registry now reproduces, both confirmed against the reference rather than assumed:

- **An override is in place.** `TESDataHandler::ConstructObject` (`0x00467bd0`) looks the FormID up, refuses a
  differing type, and otherwise runs `ClearData`/`ClearFormData`/`InitializeComponent` on the *same object* before
  `TESFile::LoadForm` applies the later record. `TESForm::SetFile` appends the later plugin to `m_kSourceFiles`, so the
  owner master does not change. Nothing is allocated or freed, and the address does not move.
- **Deletion is deferred.** `TESSaveLoadGame::DeleteForm` (`0x0085a2e0`) calls `SetFormID(0)` (`0x00485c10`, which
  removes the map key and the data-handler ID), `RemoveFromDataStructures` (`0x00483c70`), clears the editor ID and puts
  the form on `m_DeferredDeleteList`. The deleting destructor runs only when that list is flushed. `iFormID` reads 0
  from the moment of unregistering; the pointer stays readable until the flush.

Also corrected: extra-data type `0x0D` is **`ExtraScript`**, not a deletion record; `~ExtraScript` owns only a
`ScriptLocals`. The deletion entry point is `TESSaveLoadGame::DeleteForm`, not the extra-data walk.

## The first ported type: TESObjectSTAT

`TESObjectSTAT` (type 32) is the base object every static reference points at, and the first type constructed, loaded,
registered and destroyed through the hybrid layer (`src/tes_object_stat.*`).

- `TESObjectSTAT::Load` (`0x0051b280`) accepts `EDID`, `OBND`, `MODL`/`MODT`/`MODD`/`MOSD`/`MODS`, `BRUS` and `RNAM`,
  and has no default case, so an unknown tag is skipped. Only **`MODL` is a path**: `MODT` is a 24-byte-entry texture
  list, `MODD`/`MOSD` are one-byte model flags and `MODS` is the count-prefixed texture-swap list. Reading any of those
  as a string would overwrite the model, which is why the port skips them until their consumers exist. `BRUS` clamps
  above 10 to `0xff`.
- `OBND` is **six `int16`** — two three-component corners — because `TESBoundObject::LoadBoundData` (`0x0050e810`) reads
  exactly 12 bytes into two `ShortPoint3`s. `GetBoundSize` (`0x0050ebf0`) is `0.5 * |max - min|`; the constant at
  `0x01011588` is the double 0.5, not a float.
- The editor ID is not a form field: `SetEditorID_AtRuntime` puts it in `ms_pEditorIDMap`, so the port's registry owns
  the string and matches case-insensitively.

Retail evidence, `--index-stats FalloutNV.esm`:

```text
STAT records: 6785, loaded 6785, failed 0
with editor ID: 6785, with bounds: 6769, with model: 6780
sample: 0x00000001 flags 0x3 "DoorMarker" MarkerTeleport.nif radius 84.848
destroyed 6785 forms, arena live bytes 0
```

The 16 without `OBND` and 5 without `MODL` are real: `--read-plugin-record` shows `0x00000002` with `EDID`, `MODL`,
`MODB` and no `OBND`, and `0x00000015` with `EDID` and `OBND` but no `MODL`. The run also exercises the whole lifecycle
— construct, register, find by id and editor ID, delete, deferred flush — and ends with the arena at zero bytes.

## BOOK reader: original unit mapping and wire fields

`TESObjectBOOK::Load` at `0x00514930` is in the single retail `/Od` recipe unit `src/fallout_shared/tesobjectbook.cpp`
(`build/units.json`). That unit also contains MISC and unrelated methods; its source file is not a reason to port all
16 functions together. The `/Od` staging unit `src/staging/blk_00500000_od.cpp` supplies `GetTeaches` at `0x00514fd0`,
and `src/staging/blk_00400000_od.cpp` supplies the scroll-bit leaf at `0x00409700`; neither duplicates `Load`.
`src/fallout_shared/tesdescription_o2_variant.cpp` is a separate flag-variant staging file with a synthetic save-size
thunk near BOOK's save virtual. Its `units.json` addresses do not provide an alternate BOOK load body, so it is not
merged into this record reader.

The x64 `TESObjectBOOK` reader keeps the original semantic values but not the x86 class's `0xc4` layout or `BookData`
offset `+0xc0`. `SCRI`, `EITM`/`ENAM`, `YNAM` and `ZNAM` remain 32-bit FormIDs; `EAMT`/`ANAM` remain 16-bit values.
`DATA` is exactly two serialized bytes (`BookData.cFlags` and `m_cCharacterAfterFlags`); the x86 object's two bytes of
layout padding are not part of that record. The skill byte remains signed, with `0xff` meaning none, and bit 0 of the
flags byte marks a scroll.

`DESC` is not inline description text: `TESDescription::ReadDescriptionFromFile` (`0x00482d50`) stores the current
`TESFile` offset for a later read. The x64 payload decoder has no owning plugin-file cursor, so it records only that the
tag exists; it does not fabricate a pointer or claim description support. Model texture auxiliaries, destruction data,
description lookup, and save-game field restoration still need their own port and evidence. Current BOOK tests cover
record decoding and factory construction, not retail-plugin or save compatibility.

## KEYM: inherited MISC loader, separate form identity

`TESKey` inherits `TESObjectMISC` in `include/TESKey.h` and the engine factory constructs a `TESKey` for type 46
(`KEYM`). It declares no `Load` override, so the port uses MISC's record-field decoder and constructs a distinct
`TESKey` object whose type remains 46. This is a source-mapped inheritance reuse, not a filename-based deduplication.

The function map distinguishes its variants: the constructor `0x0050a5a0` is in
`src/staging/blk_00500000_od.cpp`; `Destroy` and `~TESKey` (`0x0050a670`, `0x0050a6a0`) are in the retail `/Od`
`src/fallout_shared/teskey.cpp` unit; `teskey_o2_variant.cpp` contributes only the `/O2` adjustor thunk at
`0x0050a760`. The recipe contains no separate KEYM load body. Therefore the x64 type reuses the proven MISC field
layout while preserving its own factory type; the x86 multiple-inheritance offsets and thunk are not copied.

The KEYM check constructs a type-46 object with shared MISC fields and rejects malformed shared `DATA`. It validates
the type distinction and inherited wire layout; plugin-wide KEYM counts, runtime key lookup, and save behavior remain
unverified.

## AMMO: pointer fields become FormIDs

`TESAmmo::LoadForm` at `0x00502cd0` is in `src/fallout_shared/tesammo.cpp`, the sole recipe unit containing that
loader; no alternate AMMO load body is selected from a variant file. The same unit also contains InitItem, destructor,
save helpers, and menu behavior, which are separate work. `include/TESAmmo.h` and `include/AmmoProjectileData.h`
describe an x86 runtime class whose projectile and shell-casing members are pointers. The plugin `DAT2` record is a
fixed 20-byte sequence: flags, three padding bytes, 32-bit projectile FormID, float projectile speed, 32-bit shell
casing FormID, float damage multiplier. x64 decodes those bytes explicitly, never into the pointer-bearing C++ struct.

`DATA` is an 8-byte characteristics block (float speed, flags byte, three padding bytes). `RLIC` may repeat; the x64
model stores every effect link as a FormID in file order rather than as nodes of the x86 `BSSimpleList<TESAmmoEffect*>`.
`SCRI`, `YNAM` and `ZNAM` are also kept as FormIDs. Description and abbreviation arrive under `ONAM` and `QNAM`.
This validates the record data model and factory only; form-link resolution, ammo effects, save restoration, and retail
AMMO sweep are not implemented or verified yet.

`AMEF` is the concrete target of those `RLIC` FormIDs: `TESAmmoEffect` is factory type 114, verified by
`tesdatahandler.cpp` case 114 and its constructor setting `ENUM_FORM_ID_AMEF_ID`. Its loader at `0x00599d70` is in the
single retail `/Od` `src/fallout_shared/tesammoeffect.cpp` unit. `Load` accepts `EDID`, `OBND`, `FULL`, and a 12-byte
`DATA` block. The decomp does not establish all 12 bytes' meanings, so the x64 type preserves them byte-for-byte
instead of guessing fields or carrying the x86 0x30-byte layout. Ammo effect resolution now asks the registry for type
114 and returns a native pointer-sized address per stored FormID, leaving unresolved or wrong-type links null. This is
the lookup boundary only; the engine's load-time master remap, warning behavior, effect ordering for calculations, and
`ApplyAmmoEffects` remain open.

Retail coverage exposed a wire-size rule that a strict structure-size check would get wrong: FalloutNV.esm has AMMO
`DATA` chunks of 13 bytes and `DAT2` chunks of 12 bytes. `TESAmmo::Load` requests 8 and 20 bytes respectively from
`TESFile::GetChunkData`; that function copies a shorter chunk into the constructor-zeroed destination, and for a longer
chunk copies `N-1` bytes then writes zero to byte `N-1`. The x64 decoder now mirrors this bounded behavior and decodes
the resulting fixed-width fields, without reading neighboring subrecords. `--check-ported-forms` constructs all 12,766
supported records in retail FalloutNV.esm and all 18,021 supported records across the ten installed GOG ESM files with
zero rejections. `check-gog-forms.ps1` repeats those sweeps and then constructs STAT records from all ten files in the
installed master order: 9,688 records, 9,667 created forms, 21 in-place overrides, zero failures or type mismatches,
and zero allocator bytes after destruction. This covers decoding/factory construction and STAT load-order behavior,
not semantic parity for dropped components or load-order overrides of other types.

## EYES: flag byte and inherited name/texture components

`TESEyes::Load` (`0x005fc220`) and its constructor (`0x005fc050`) are in the single retail `/Od` recipe unit
`src/fallout_shared/teseyes.cpp`. The x86 object is `0x34` bytes: its owned fields are inherited from `TESFullName` and
`TESTexture`, plus one flag byte at `+0x30`; there is no EYES-owned OBND field. Its loader forwards OBND to the generic
`TESForm::readOBNDSubRecord`, loads `FULL` and `ICON` through those components, and reads one byte for `DATA`. The x64
reader stores the full name, icon path and flag byte independently of the old offsets, validates OBND's 12-byte wire
size without pretending to model its generic handler, and leaves EDID with the form registry.

Flag behavior follows `IsFlagSet`/`SetFlag`, `IsNotFlag2Set`/`SetMale`, and `IsFlag4Clear`/`SetFemale` at
`0x005fc4d0`–`0x005fc5b0`: bit 0 is the generic flag, bit 1 clear means male allowed, and bit 2 clear means female
allowed. The function map contains no alternate EYES loader body; `TESNPC::SwapEyes` is a separate reference-side
consumer and does not duplicate this record implementation. This form port does not yet model generic OBND storage,
save restoration, or NPC eye selection.

## CLAS: legacy/current class data and attribute extension

`TESClass::Load` (`0x005f6930`) is in the retail `/Od` `src/fallout_shared/tesclass.cpp` unit. The constructor body
(`0x005f6610`) is independently reconstructed in `src/staging/blk_005e0000_od.cpp`; it calls the class reset path and
sets factory type 7. Do not treat that staging file as an alternate CLAS loader. No separate CLAS optimization-variant
file supplies another `Load` body.

`TESForm::GetDataSizeAdded` (`0x00486620`, called `GetDataSizeAdjustment` by the local declaration) computes seven
extra bytes because `TESClass` contains `TESAttributes`. `TESClass::Load` therefore distinguishes bare 24-byte legacy
and 28-byte current `DATA`, plus 31-byte legacy+attributes and 35-byte current+attributes blocks. The legacy block has
three tagged skill values; the fourth remains the constructor default (`ActorValue::None`, -1). The current block has
four. Both preserve class flags, services, training skill and training level at their fixed wire offsets. `ATTR` is a
standalone seven-byte override, defaulting to seven fives. x64 stores these explicit-width values, not the x86
multiple-inheritance layout or enum/padding offsets. Fallback DATA reads mirror the reference's bounded 28-byte
`GetChunkData` behavior.

`DESC` only stores a file cursor for deferred text loading, so this payload reader records its presence without inventing
a string or pointer. Retail plugin bytes are little-endian; the Xbox endian-conversion path is not implemented.
`CheckData` skill validation and full class save-form integration remain open. The derived-form save payload codec now
matches `TESClass::SaveGame`/`LoadGame`: change-mask bit 1 (`2u`) gates four signed 32-bit skill IDs (16 bytes),
encoded little-endian after the base form payload. The decoder leaves both cursor and object unchanged on short input.
This covers only the CLAS-specific appended bytes; it does not claim complete save-game compatibility.

## WEAP: loader and data ownership map (not ported)

The canonical retail implementation is `src/fallout_shared/tesobjectweap.cpp` (72 functions). Its `LoadForm` at
`0x0051f630` is the `TESObjectWEAP::Load` vtable entry (slot 8); it checks form type 40, loads the record header, then
dispatches subrecords. The same unit contains the constructor (`0x0051d770`), `InitItem`, `ResetFormData`, `ClearData`,
and the WEAP `LoadGame`/`SaveGame` methods. These lifecycle and save functions belong to the future port along with
the record decoder; gameplay methods such as projectile selection and firing should be ported with their consumers,
not treated as record parsing.

Do not merge similarly named source files by filename. `tesobjectweap_h_unit.cpp` is an `/Od` header-unit bucket with
only `SetMeleeBlockSound` (`0x00521690`) and `GetWeightForForm` (`0x004be380`), separate from the 72-function loader
unit. `tesobjectweap_o2_variant.cpp` is an `/O2` flag-variant bucket containing a low-confidence adjustor-thunk guess
at `0x00525c00` plus `NiMatrix3::ToEulerAnglesZXY` from Gamebryo (`0x00a59400`); it is not an alternate WEAP loader
or a second class definition. Preserve these provenance distinctions while choosing each function's actual owner.

The reference `include/TESObjectWEAP.h` class is `0x388` bytes in x86 and has extensive multiple inheritance. Its
pointer-bearing data includes the projectile, critical/VATS spells, sounds, impact data, mod forms, and first-person
static objects. On disk, these references are 32-bit FormIDs; keep those fixed-width IDs in the record model and
resolve them through the x64 registry. Runtime object links must be native pointers/handles, never fields copied from
the x86 offsets. `WeaponProperties`, `WeaponCriticalData`, and `WeaponVATSData` are wire-adjacent typed payloads, not
safe-to-reuse x86 class layouts: the loader calls endian helpers and applies record-version-specific migration to
`DNAM` (form versions below 12, below 14, and current), then reads `CRDT`, `VATS`, and the texture-swap `MODS` data.
Keep their serialized widths and version transformations explicit when implementing a native model. The 0x388 class
size and member offsets are reference evidence only; none should be asserted in the x64 representation.

The x64 tree now has a standalone fixed-width DNAM decoder in `tes_object_weap_data.*`. It keeps the 0xcc-byte wire
block as bytes, exposes the projectile slot as a 32-bit `FormId`, preserves the 0.1/0.5 default fire delays for short
chunks, and reproduces the <12 and <14 attack-animation migrations. For current records it also applies the source's
grip, limb multiplier, skill, resistance, and signed weapon-type validation. The decoder tests these branches with
synthetic payloads. The same module now decodes the 16-byte `CRDT` and 20-byte `VATS` blocks with explicit 32-bit
spell FormIDs, while retaining the reference constructor defaults and fixed-chunk copy behavior. These decoders have
synthetic tests; GOG WEAP records are not yet constructed through the form factory. This is only the fixed data-block
slice: full WEAP subrecords, construction, runtime behavior, and save payload remain open.

## VTYP: one-byte voice type data

`BGSVoiceType::Load` (`0x005f01a0`) is in the sole retail `/Od` recipe unit `src/fallout_shared/bgsvoicetype.cpp`.
The constructor body (`0x005effc0`) is recovered in `src/fallout_shared/bgslistform.cpp`; it sets type `0x5d` (93),
matching factory case 93 and the VTYP fourcc. The loader handles EDID, generic OBND, and `DNAM` (byte), with unknown
subrecords ignored. The hex switch value `0x4d414e44` decodes to `DNAM`; it is not `DATA`. The x64 reader preserves
that wire byte and does not carry the x86 `VoiceTypeString` member's raw pointer. Voice-string runtime behavior, save
restoration and menu/audio use remain open. No alternate VTYP loader unit is listed in the recipe.

## MICN: menu icon texture path

`BGSMenuIcon::Load` (`0x00590350`) is in the sole retail `/Od` recipe unit
`src/fallout_shared/bgsmenuicon.cpp`. Its constructor (`0x00590210`) is supplied by the `/Od` staging source
`src/staging/blk_00580000_od.cpp`, based on the `BGSMenuIcon` object-file call graph. The factory's type-5 case in
`TESDataHandler::ConstructObject` constructs `BGSMenuIcon`. The loader checks type 5, forwards OBND to the generic
`TESForm::readOBNDSubRecord`, and handles EDID plus ICON; `TESIcon` inherits `TESTexture`, so ICON is a texture path.
The x64 form stores that path without carrying the two-base x86 layout. EDID stays in the registry, and the generic
OBND handler is not claimed as ported. Save/copy behavior and menu icon lookup are still open.

## FURN: ACTI record data plus marker mask

The engine factory constructs `TESFurniture` for type 39 (`0x27`), confirmed by case 39 in
`TESDataHandler::ConstructObject` (`src/fallout_shared/tesdatahandler.cpp`). Its constructor body at `0x00508e00` and
`TESFurniture::Load` at `0x00508fd0` belong to the same retail `/Od` recipe unit,
`src/fallout_shared/tesfurniture.cpp`. The same unit includes the `TESObjectACTI` base constructor at `0x005104f0`.
`tesfurniture_o2_variant.cpp` contains only a guessed secondary-base adjustor thunk at `0x00509a00`, not a second
constructor or loader, so no alternate FURN body is merged into the port.

FURN's loader handles the ACTI common subrecords (including EDID, OBND, FULL, model, script, sounds, and activation
prompt) and adds `MNAM`, read into `m_iMarkerCount` as one 32-bit word. The reference field is at `+0x90` in the
0x94-byte class, but the x64 representation stores the value as `uint32_t` and reuses the semantic ACTI fields without
copying that layout. Bits 30 and 31 represent can-sit and can-sleep; bits below 32 can also be queried as marker flags.
ACTI's current record reader still omits destruction-component and texture-swap behavior; this FURN reader inherits
those limitations. Save behavior, initialization against 3D furniture markers, and runtime furniture interaction are
not yet ported.

## GLOB: split source unit for constructor and loader

`TESGlobal` type 6 is created by constructor `0x005a6320` in `src/fallout_shared/tesobjectstat.cpp`, while `Load` at
`0x005a64b0` and the destructor/save/copy methods are in `src/fallout_shared/tesglobal.cpp`; `build/units.json` assigns
them to separate `/Od` units. The file name `tesobjectstat.cpp` is not evidence that the GLOB constructor belongs only
to STAT. `tesobjectstat_o2_variant.cpp` contributes a STAT destructor adjustment thunk at `0x0051b6d0`, not a GLOB
implementation, and is not folded into this type.

The x64 GLOB data reader accepts `EDID`, `OBND` (12 bytes), `FNAM` (one type byte), and `FLTV` (four-byte float).
Constructor defaults are type `'s'` and value `0.0`; GLOB owns its EDID string in the same way as the reference
`cFormEditorID` member. Float bytes are explicitly decoded as little endian. This port enables typed global lookup and mutable in-memory values, but does not yet apply globals to scripts,
load them from the complete master order, or serialize/save their changes.
