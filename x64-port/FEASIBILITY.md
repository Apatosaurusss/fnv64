# Can the remaining work be built?

The scoping documents classify what each subsystem needs. This asks the different question: of the parts we have not
proven yet, is any of them *impossible* rather than merely large? The answer comes from probing the image, not from
optimism.

## Probe: the image-only data

Three tables were flagged as "exists only in the image". Each was read through `tests/probe`:

| Table | Result |
| --- | --- |
| Initial-data sizes, `0x011a2230`, stride 3 | **readable.** Entries decode as `(size, isRef, isCell)`: `(0,0,0)`, `(8,0,1)`, `(0x0a,0,1)`, `(4,0,1)`, `(0x1b,1,0)`, `(0x1f,1,0)`, `(0x22,1,0)` — matching the loader's documented 0x1b/0x1f/0x22 for reference initial data |
| Parameter metadata, `0x0118cdd0` | **readable.** Decodes as 8-byte `(type, flags)` pairs: `(0,0)`, `(1,1)`, `(2,1)`, `(3,0x100)`, `(4,0x100)`, `(5,0)` … — enough to rebuild condition/command argument decoding |
| Effect-archetype factory, `0x01183324`, 37 × 0x10 | **all zeros at rest.** The table is constructed at run time, so it cannot be dumped statically |

So two of the three are ordinary extraction work — the same method as the record-type, save-type and script tables.
The third is the one interesting case.

## The one runtime-built table

`DAT_01183324` maps 37 archetypes to factories that construct `ActiveEffect` subclasses. At rest it is zeroed, so the
mapping has to come from somewhere else. Three routes, in order of preference:

1. **The reconstructed dispatch.** `EffectArchetypes::Activate` (`0x00403ab0`) is in the tree; if its switch or its
   call sites name the classes, the mapping is source-derived.
2. **RTTI.** The image names **771 effect-related classes** in its symbol tables (`ValueModifierEffect`, `ShieldEffect`,
   `ScriptEffect`, `VampirismEffect`, …). An archetype's factory constructs one of them, and the constructor's RTTI
   pointer identifies it.
3. **Dynamic capture.** Only if 1 and 2 fail: read the initialized table from a running process. This is the one method
   that requires executing the game, so it is last.

This is a real unknown, but a bounded one: 37 entries, each a pointer to a class the image already names.

## Classification of everything still open

| Class | Examples | Verdict |
| --- | --- | --- |
| Extractable from the image (proven) | record-type table, save form-type table, script command/block/console tables, initial-data sizes, parameter metadata | **done or trivial** |
| Runtime-initialised data | effect-archetype factory | **derivable** via source/RTTI; bounded at 37 entries |
| Replaceable middleware | Havok 7.1 (1.46 MB), Bink, DirectShow MP3, libvorbis, D3D9 shaders | **feasible by replacement**; large, known cost |
| Statically linked and reconstructed | Gamebryo, SpeedTree, FaceGen, Havok glue | already in the tree; ABI work only |
| Unreconstructed stubs | `MagicTarget::GetEffectiveness` returns 1.0f; some factory bodies | **recoverable** by disassembly of the matched function |
| ABI and layout | 4-byte pointers, `__thiscall`, raw vtable slots, x86 `CRITICAL_SECTION` | design problem, solved subsystem by subsystem |
| 32-bit binary plugins | NVSE and every native `.dll` plugin | **not buildable in x64 as-is.** Requires the plugin author to ship x64, or a compatibility layer |

## Verdict

**The base game slice is buildable.** No item in the schedule is blocked by missing information; the two data tables that
were genuinely absent are now either extracted or derivable, and the third class of unknown — middleware — is a
replacement cost, not a feasibility question.

The only genuinely impossible item is running **32-bit native plugins** in a 64-bit process. That is not required for the
base game, DLC or save compatibility, and every x64 port faces it. It only affects the modding milestone, and it is a
policy decision (ship x64 plugin support, or document that native plugins need x64 builds) rather than a technical
blocker.

What would falsify this: a *core* behaviour that depends on runtime-built data with no source, RTTI or static
counterpart. The archetype table is the only candidate found, and it fails that test — its classes are named in the image.

## What this means for the estimate

The earlier "8% done, 60–70% of the risk retired" stands, with one adjustment: the residual risk is **breadth and
middleware replacement**, not unknowns. That is a scheduling problem — 70,000 functions and two libraries — not a
question of whether the thing can exist.

## De-risking order

1. Derive the archetype mapping from `EffectArchetypes::Activate` and RTTI; add it as a table with provenance in the
   same style as the script tables.
2. Choose the Havok path (replace with Jolt/Bullet, or license an x64 Havok) before any cell work, because the character
   controller and ragdoll code sit on it.
3. Decide the plugin policy for the compatibility milestone.
