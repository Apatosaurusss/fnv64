# Character and inventory

The actor family is about **0.5 MB** before physics: `actor.cpp` 255 KB, `playercharacter.cpp` 131 KB, `highprocess.cpp`
180 KB, `inventorychanges.cpp` 102 KB.

## Sizes

| Class | Size | Notes |
| --- | ---: | --- |
| `TESObjectREFR` | 0x68 | base reference |
| `MobileObject` | 0x88 | adds `pCurrentProcess` at +0x68 |
| `Actor` | 0x1b4 | ragdoll +0xac, actor-value modifier lists +0xd0/+0xe0, combat +0x104, mover +0x190 |
| `Character` | 0x1c8 | `pBiped` +0x1b4, armour rating +0x1b8 |
| `PlayerCharacter` | 0xe50 (PDB 0xe4c) | three 77-entry actor-value arrays at +0x244, +0x378, +0x4b0 |

## Per-frame update

```
ProcessLists::UpdateProcessLists   0x0096d810
 -> UpdateLowProcesses / UpdateMiddleHighList / RunActorUpdates 0x0096c7c0
    -> Actor::Update                0x00888b50  (9,413 bytes, takes xkActorLock)
       -> pCurrentProcess->Update   HighProcess::Update 0x008eeec0 (13,021) or MiddleHigh
       -> pCurrentProcess->UpdateActor
       -> Actor::UpdateMovement     0x00886cb0
          -> MobileObject::Move     0x0092f260
             -> bhkCharacterController::Move 0x00c73170 (Havok character proxy)
```

The player is special-cased: `Actor::UpdateMovement` skips the generic `Move` when `this == g_thePlayer`, and
`PlayerMover::Update` (`0x009e9e50`) drives movement instead. **That per-frame caller is not in the reconstructed set**,
the same class of gap as the physics frame driver.

## Actor values

The model is `base + permanent + temporary + script + damage`, and it is explicit in
`PlayerCharacter::GetActorValue` (`0x0093ac20`):

- base values and overrides through `Actor::pBaseValueOverrides` (+0xe0);
- permanent modifiers (+0xd0) and two `ActorValueModifierList`s;
- three 77-entry arrays on the player: `ActorValueModifierData` (+0x244), `m_afScriptModifiers` (+0x378),
  `ActorValueData` (+0x4b0), with health in `ActorValueState` (+0x4ac);
- damage/restore through `Actor::ApplyActorValueDelta` (`0x00881130`) and the `PlayerCharacter::DamageModActorValue*`
  overrides.

Armour does not write the damage array: damage resistance and threshold are derived actor values whose callbacks query
equipped armour (`Character_GetArmorDamageResistance` `0x008d22b0`).

## Inventory

Ownership is a chain, not a container of values:

```
TESObjectREFR +0x44 -> ExtraDataList (0x20)
   ExtraContainerChanges (0x10) -> InventoryChanges (0x14)
      BSSimpleList<InventoryStackRecord*>
         InventoryStackRecord -> BSSimpleList<ExtraDataList*>   (per-item state)
                              -> pContainerObj (TESBoundObject)
```

Base inventory lives on `TESActorBase`/`TESContainer`; `InventoryChanges` is the **delta** list. Per-item condition,
worn/equipped state, mods, poison and ownership live in the item's own `ExtraDataList` inside the stack record.
`BipedAnim` (20 slots, 0x2b4) is rebuilt from equipped items and never serialized.

## Save state

| State | Function | Address |
| --- | --- | ---: |
| Actor scalars, refs, modifiers, mover | `Actor::SaveGame` | `0x008aaf40` |
| All 77-entry value arrays and player state | `PlayerCharacter::SaveGame` | `0x009590f0` |
| Inventory delta | `InventoryChanges::SaveGameBGS` | `0x004d4090` |
| Modifier lists | `ModifierList_SaveGameBGS` | `0x00937b50` |
| AI process state | `HighProcess_SaveGame` / `MiddleHighProcess_SaveGame` | `0x008fc4f0` / `0x00926a20` |

Non-player actors save their modifier lists only under change flags `0x80000`/`0x800000`/`0x400000`; the player writes all
three arrays unconditionally. That asymmetry is save-visible.

## Blockers

- **`g_thePlayer`** (`0x011dea3c`) is referenced by dozens of units; the player is a process global.
- **No `Actor` vtable is bound in `units.json`.** Actor has five bases (`MobileObject`, `MagicCaster`, `MagicTarget`,
  `ActorValueOwner`, `CachedValuesOwner`), so `this`-adjustment thunks are 32-bit assumptions until it is recovered.
- **Layouts**: `PlayerCharacter` alone has 203 PDB members, many still unnamed, and its size already disagrees with the
  PDB by four bytes.
- **Threading**: `xkActorLock` around `Actor::Update`, a process-list spin lock, and Havok's job queue gate actor
  registration.
- **Two missing frame drivers**: `PlayerMover::Update` and `bhkWorld::StepSimulation` have no caller in the tree.

## Shortest genuinely playable path

1. `TESForm` + `TESObjectREFR` + `MobileObject`, plus `ExtraDataList`/`ExtraContainerChanges`.
2. Cell and world, `bhkWorld`, and a frame driver that steps simulation and syncs transforms.
3. `Actor::ConstructorInitialize`, `Character::Character`, `PlayerCharacter::PlayerCharacter`.
4. `ActorValue::RegisterActorValues`, `GetBaseActorValueF`, `GetActorValue`, health/fatigue/AP initialisation.
5. Empty inventory and fists; equipment only if needed.
6. Input → `PlayerMover` mode bits (run `0x200`) → `PlayerMover::Update` → `MobileObject::Move` →
   `bhkCharacterController::Move`.
7. Per-frame ordering: process lists, `Actor::Update`, movement, Havok step.
8. Camera, 3D and animation updates, without which the actor moves but is not visibly walkable.

Save/load and full perk fidelity can follow; steps 1–8 are the slice.
