# Conditions, magic and effects

## Conditions

| Class | Size | Key fields |
| --- | ---: | --- |
| `TESConditionItem` (CTDA) | 0x1c | operator bits 5–7 and OR/run-on bits at +0x00; comparison value or global +0x04; function code +0x08; two params +0x0c/+0x10; run-on type +0x14; run-on ref +0x18 |
| `TESCondition` / `PerkEntryConditionSet` | 0x8 | `BSSimpleList<TESConditionItem*>` |

List evaluation is `PerkEntryConditionSet::IsTrue` (`0x00680c60`, 769 bytes); the per-item work is
`TESConditionItem::IsTrue` (`0x00681600`). Each item folds into an accumulator using the OR bit, then compares through
`CompareFloatsByCondition` (`0x00681050`) against a literal or a `TESGlobal`.

**Dispatch is a table lookup, not a switch** (`tesconditionitem.cpp:122-135`):

```cpp
FUNCTION_DATA* dValue = (FUNCTION_DATA*)((TESTopicInfoData*)this)->GetLinkToList();
if (g_scriptCommands[dValue->iFunction].eval && ...)
    ... eval(pTarget, bResult, dValue->param2, pParam)
```

The table is the same `g_scriptCommands` (`0x01190910`) the script VM uses — 640 records, 40-byte stride — and the
condition function is the `+0x20` slot, one per command. So the 640 commands, 38 blocks and 206 console commands dumped
into `script_commands.hpp`/`script_tables.hpp` are also the condition dispatch surface; only the function pointers are
missing, and they are image addresses a port replaces.

Argument decoding happens twice: at load/init through `TESParameters_InitItem` (`0x00681fb0`) using the parameter type
tables `DAT_0118cdd0`/`DAT_0118cdd5`, and at evaluation time by each command body casting its raw operands.

## Effects

| Class | Size | Key fields |
| --- | ---: | --- |
| `EffectItem` | 0x24 | magnitude, area, range, actor value, `m_pEffectSetting` +0x14, cost, **conditions +0x1c** |
| `EffectSetting` | 0xb0 | flags, base cost, associated form, resistance AV, archetype, effect id |
| `ActiveEffect` | 0x48 | vtable, magnitude +0x04, spell +0x08, effect +0x0c, flags +0x18, elapsed +0x1c, duration +0x20, target +0x24, caster +0x28, spell type +0x2c, source +0x3c, magic item +0x44 |
| `MagicTarget` | 0x10 | 12 virtuals, dispel list, active-effect list |
| `MagicCaster` | 0xc | 20 virtuals, target light, state |
| `MagicItem` | 0x1c | name + effect list |
| `EffectItemList` | 0x10 | list + count |

A `MagicItem` is an effect list; the concrete class is chosen by `GetSpellType` — spell, disease (1), enchantment (6),
potion (7), wortcraft (8).

### Apply

```
MagicCaster::CastMagicItem            0x00815740
 -> FindTargets / LaunchMagicProjectile 0x00815d00
    -> MagicCaster::CreateActiveEffect  0x00815cd0
       -> MagicEffectSystem::Activate   0x00403ab0
          -> DAT_01183324[archetype].factory(...)   (37 entries x 0x10)
          -> ActiveEffect::InitFromSource 0x008041c0
    -> MagicCaster::AddEffectToTarget   0x00817940
       -> MagicTarget::AddEffectToTarget 0x008230f0
          -> MagicTarget::AddActiveEffect 0x00823210  (resistance, stacking, Copy 0x00803fe0, Finalize 0x00804160)
```

The archetype factory table at `DAT_01183324` is image data: 37 entries mapping `ARCHETYPE_*` to the concrete
`ActiveEffect` subclass. That table is the magic equivalent of the script command table — contents not in source.

### Per frame, and removal

```
Actor::ConfigureActorState       0x008c3c40
 -> MagicTarget::UpdateActiveEffects 0x00823c40
    -> ActiveEffect::UpdateEffect     0x00804560
       -> AdvanceEffect               0x008043f0  (checks the effect's own conditions)
    -> MagicTarget::RemoveEffect      0x008251c0
       or Dispel 0x00824400 -> DispelQueuedSpells 0x00824370
```

So an `EffectItem`'s embedded condition list is evaluated every frame through the same condition path. Potions,
diseases, enchantments and radiation all reach the same `ActiveEffect` machinery; radiation differs only in that a
`BGSRadiationStage` form selects the `SpellItem` to cast.

## Blockers

- **4-byte-pointer layouts in every class above** (sizes and offsets are x86).
- **Two static tables not in source**: `g_scriptCommands` (`0x01190910`) for conditions and `DAT_01183324` for effect
  archetypes. The names and opcodes of the first are already in `script_commands.hpp`; the factory table's contents are
  still image-only.
- **Vtables and RTTI**: 12/20/20 virtuals across the magic classes, with raw slot arithmetic and `dynamic_cast` across
  the item hierarchy.
- **Absolute globals**: `g_thePlayer` `0x011dea3c`, `g_scriptCommands`, the data handler, and the 32-bit `FormHeap`.
- **x86 ABI**: `__thiscall` members, `__cdecl` callbacks taking raw `void*` and `double&`, and compiler-dependent local
  ordering that the reconstruction deliberately preserves.
- **Save compatibility**: `ActiveEffect::SaveGame` writes 4-byte caster, target and source IDs with x86 doubles.
- **Unrecovered pieces**: `MagicTarget::GetEffectiveness` is a stub returning `1.0f` (`0x00822a70`); some effect factory
  pointers and variant bodies are staged separately.

## Consequence

Conditions and magic are cheap in bytes and expensive in coupling: they sit on the script command table, the form
hierarchy, the actor update loop and the save format at once. They belong after forms and the command table — which is
now mostly in place — and before combat.
