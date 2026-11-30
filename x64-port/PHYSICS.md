# Physics (Havok 7.1.0)

`src/havok` is **902 units, 5,921 functions, 1,461,098 bytes**; the engine's `src/bshavok` glue is 40 functions /
6,551 bytes. Together that is 8.5% of the tree's bytes and the largest single library. Havok identifies itself as SDK
`0x111d4` (70100 = 7.1.0) and rejects any other version at world construction.

## Largest units

| Unit | Functions | Bytes |
| --- | ---: | ---: |
| `common/internal/geometryprocessing/mesh/hkgpmesh.cpp` | 160 | 79,288 |
| `.../convexhull/hkgpconvexhull_..._variant.cpp` | 43 | 44,734 |
| `physics/dynamics/world/hkpworld.cpp` | 176 | 33,283 |
| `physics/constraintsolver/solve/hkpsolver_..._variant.cpp` | 5 | 24,050 |
| `physics/constraintsolver/constraint/atom/hkpbuildjacobianfromatoms.cpp` | 25 | 20,499 |
| `physics/collide/broadphase/3axissweep/hkp3axissweep.cpp` | 50 | 17,839 |
| `common/serialize/data/dict/hkdataobjectdict.cpp` | 188 | 17,301 |
| `physics/dynamics/world/simulation/continuous/hkpcontinuoussimulation.cpp` | 38 | 16,108 |

By area: collision 453,379 bytes; common base/serialize/debug 263,872; geometry cooking 195,364; dynamics/world 225,173;
constraint solver 78,176; animation/ragdoll 84,060; character controller 14,745.

## World

`TESObjectCELL::InitHavok` (`0x00552dc0`) builds the initializer and `CreateWorld` (`0x00554010`) constructs `bhkWorldM`,
which builds the `hkpWorld` (`0x00c95a80`, 4,000 bytes).

| Type | Size |
| --- | ---: |
| `bhkWorld` | 0xa0 |
| `bhkWorldM` | ~0xd0 |
| `hkpWorld` | 0x350 |
| `hkpCollisionDispatcher` | 0x1e50 |
| `bhkRigidBody` (engine) | 0xe0 |
| `hkpRigidBody` (Havok) | 0x220 |
| `hkpCharacterProxy` | 0xc0 |
| `bhkRagdollController` | 0x2d0 |

The broadphase is a 3-axis sweep (`0x00d13bd0`); the dispatcher is created inside the world constructor; the default step
is `0.016666668` (1/60) and the world rejects any SDK other than `0x111d4`.

## Object integration and transform sync

```
bhkCollisionObject::CreateObject   0x00c65830
 -> bhkRigidBody::CreateObject     0x00c8ed70
    -> bhkRigidBody::Init          0x00c8d650
       -> new hkpRigidBody         0x00ca8c90
       -> bhkWorldObject::Add      0x00c85810
          -> bhkWorld::Add         0x0056d2c0 / 0x00c6b3c0 (batched: 100 pending, 3,000 per flush)
             -> hkpWorld::addEntity 0x00c914d0
```

Sync is explicit in both directions: `NitohkTransform` (`0x00c65b00`, 1,007 bytes) pushes the scene transform into the
body after distance and velocity checks; `hktoNiTransform` (`0x00c65a80`) reads rotation and position back unless the
body is keyframed.

**The frame-loop caller is not in the reconstructed set** — neither `StepSimulation` nor the Havok→Ni copy has a
literal caller in the tree. The only caller of `NitohkTransform` is `bhkBlendCollisionObject::ForceUpdateWorldData`
(`0x00c81890`). A port must supply the frame driver.

## Step

`bhkWorld::StepSimulation` (`0x00c6ae70`, 508 bytes) flushes batched entities and constraints, then loops
`stepDeltaTime` (or `stepMultithreaded`) until the world reaches the marker, followed by listeners and the debugger.

Timestep: frame delta at `DAT_011afe68`, clamped to **166.67 ms**, multiplied by the `BSTimer` global multiplier and a
physics scale capped at 1.0, with at most **3 substeps** per frame (1 in quick-sim). No per-cell body or constraint count
is recorded in the tree; a runtime census would be needed.

## Where the bytes actually are

The engine-side controllers are larger than the Havok internals they drive:

- `bhkRagdollController`: **78 functions / 35,251 bytes**, of which **77 / 34,901 are outside `src/havok`** (`DoFootIK`
  4,364; `BoneTrack` 3,369; `Init` 1,718; `castRay` 1,624; `DoLookAtIK` 1,608).
- `bhkCharacterController`/`Proxy`: **120 / 27,370 bytes** outside, versus 23 / 11,821 inside Havok (`Move` 3,423;
  `processConstraintsCallback` 4,146; `InitShapes` 3,422).

So replacing Havok does not remove the physics work: the wrappers, character controller and ragdoll controller are
separately compiled engine code that calls Havok APIs directly.

## Blockers

1. **32-bit pointers and fixed offsets** — `bhkRigidBody` stores `hkpRigidBody*` at `+0x08`; motion views at
   `0x120/0x140/0x160/0x170`; `hkpWorld` 0x350, dispatcher 0x1e50.
2. **Vtables and slot dispatch** — `bhkWorld::GetHkpWorld` goes through slot 37; seven vtable addresses are baked into
   call sites.
3. **Inline assembly: 107 `__asm` lines in 62 Havok units** — animation decompression, job queue, convex hull, collision
   agents, `rdtsc`. The tree cannot compile as x64 as-is.
4. **SIMD and alignment** — 17,021 `_mm_` lines in 485 units, 1,398 `__declspec(align(16))` lines in 439 units;
   `hkVector4` is `__m128`. x64 has SSE2, but alignment and `__thiscall` differ.
5. **Custom allocators** — `hkMemoryRouter`, thread memory, free-list and solver allocators; mixing them with a new
   backend is unsafe.
6. **Serialization** — `hkDataObjectDict` (17,301 bytes) and `hkDataObjectUtil` encode member offsets, type tables and
   32-bit fixups; the world refuses other SDK versions.

## Replacement options

- **Havok 7.1 x64** — best behavioural parity, worst availability: no x64 7.1 binary exists here, and every wrapper offset
  and slot call must be rewritten anyway.
- **Bullet / Jolt / Rapier** — needs an adapter for world lifecycle, entity creation, transform sync, motion types,
  collision filters, raycasts and linear casts, the constraint set (hinge, limited hinge, prismatic, stiff spring,
  ball-and-socket, ragdoll, wheel), character proxy/manifold, ragdoll construction and motors, listeners, and the NIF
  `bhk*` shape/constraint blocks plus saved `RagDollData`.
- **Coordinate conventions** — `NI2HK`/`HK2NI` and the 16-byte `hkVector4` layout are pervasive; unit scale and
  handedness must be preserved at the wrapper boundary.

## Consequence

Physics is the one subsystem where a library swap is a project in itself: 1.46 MB of internal code to discard, and
~62 KB of engine-side controller code that must be ported either way. It belongs after forms, the allocator and the
world, not before.
