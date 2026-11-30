# AI and combat

`src/fallout/ai` is **157 units, 4,008 functions, 1,358,445 bytes** — the largest gameplay subsystem. Units are built
`sp1 /MT /Od /Oy- /GS /EHsc /Gy`; the `/Od` is part of the byte-match recipe, not an optimisation choice to carry over.

## Largest units

| Unit | Functions | Bytes |
| --- | ---: | ---: |
| `ai/actor.cpp` | 807 | 255,460 |
| `ai/highprocess.cpp` | 352 | 179,933 |
| `ai/playercharacter.cpp` | 251 | 131,180 |
| `ai/middlehighprocess.cpp` | 178 | 94,294 |
| `ai/lowprocess.cpp` | 123 | 50,484 |
| `ai/processlists.cpp` | 133 | 49,537 |
| `ai/combat/combatstate.cpp` | 141 | 41,338 |
| `ai/movement/detailedactorpathhandler.cpp` | 73 | 38,509 |

By area: high/low process 347 KB; actor core 518 KB; combat 305 KB; pathfinding 66 KB; process lists 66 KB; packages
54 KB. Detection has no unit of its own — it lives inside `actor.cpp`, `highprocess.cpp` and `processlists.cpp`.

## Frame loop

`AILinearTaskThreadManager::AIThreadCombined` (`0x008c7bd0`) runs, in order: animation updates, magic updates, light
value, player-cell actors, **detection for all actors**, movement, `RunActorUpdates`, ragdoll animation.

Per actor: `ProcessLists::RunActorUpdates` (`0x0096c7c0`) walks the high tier and calls `Actor::Update` (`0x00888b50`,
9,413 bytes), which takes a spin lock, runs the process (`HighProcess::Update` 13,021 bytes or `LowProcess::Update`
5,658), updates water/breath/radiation, gates idle/furniture/dialogue, then movement. `HighProcess::Update` is where
packages and detection run, including the procedure dispatch table `DAT_011a3ff0[procedure][info]`.

## Combat

```
CombatController::Update        0x0097da50
 -> CombatPlanner::CreatePlan, ExpandNode 0x009950c0
 -> CombatProcedureAttackRanged::UpdateRangedAttack 0x009d0a30
    -> Actor::QueueAttack       0x008935f0   (plays the attack animation)

animation event
 -> Actor::HandlePostAnimationActions 0x008ba600
    -> TESObjectWEAP::Fire      0x00523150
       -> Projectile_Launch     0x009bca60 -> projectile->Initialize 0x009bda10

hit
 -> Actor::HitMe                0x0089a760  (11,898 bytes)
    -> Actor::DoDamage          0x0089d6f0
       -> CombatController_DamagedByAttacker, ApplyDamageToActor, TESObjectREFR_DamageObject
    -> Actor::DoHealthDamage    0x00898650 -> Actor_Kill
```

Projectiles are per-frame objects (`Projectile::Move` `0x009bf370`, `AddImpact`/`ProcessHit` `0x009bf5a0`) that build a
`Hit` record and hand it to the damage sink.

## Detection

`ProcessLists_RunDetectionForAllActors` (`0x0096c330`, 991 bytes) sweeps the player against every actor:
`Actor_GetDetectionLevelAgainstActor` (`0x008a0d10`, 2,454 bytes) → `Actor::LineOfSight` (`0x0088c240`) →
`ComputeDamageResult` (`0x00642ed0`). Line of sight checks the view cone, picks eye or sneak height, raycasts, and accepts
either no hit or a hit within 25 units of the target.

## Pathfinding

`Actor::SetPathfindingGoal` → `ActorMover::SetGoal` → `BackGroundBuildPath` (`0x009db090`) creates a request;
`Pathing::BuildPath` (`0x006d0900`) branches by request type, marks reachable triangles (`0x006d7f40`), runs A*, and
appends node locations. Following is `ActorMover::Update` (`0x009dc120`) → `DetailedActorPathHandler::UpdateMovementState`
(`0x009e0a00`, 3,125 bytes). Everything depends on the navmesh structures in `WORLD.md`.

## Blockers

- **Absolute globals**: `g_thePlayer` `0x011dea3c`, process lists `0x011e0e80`, spin lock `0x011f11a0` — 509, 237 and 66
  references respectively inside AI code alone.
- **Raw vtable slots**: `[0x26c/4]`, `[0x230/4]`, `[0x324/4]` in `actor.cpp`; combat procedure function-pointer casts.
- **x86 layouts**: 1,642 `this + 0xNN` accesses in AI sources (`+0x190` path manager, `+0xac` ragdoll, `+0x18d` teammate).
- **4-byte containers**: 820 `BSSimpleList`/`NiTPointerMap`/`BSSimpleArray` references.
- **Allocator**: 142 `operator new`, 32 `AutoMemContext`, 35 `MemoryManager`, 16 `FormHeap` sites.
- **Assembly**: four `__asm` blocks, including `fsincos` in weapon spread math.
- **Threading**: three AI threads with a `RecursiveSpinLock`, time-budgeted low/mid lists, and detection split across two
  threads. This is the most concurrency-heavy subsystem in the tree.
- **Hidden tables**: the procedure dispatch table `DAT_011a3ff0` is image data, like the script tables were.

## Consequence

AI is where the port's architecture gets tested: it is the largest subsystem, the most threaded, and it sits on the
form hierarchy, the navmesh, physics and animation at once. Nothing in it blocks the first playable slice, which needs
only the player and a walkable cell.
