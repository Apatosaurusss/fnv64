# Animation playback

Animation lives in `src/gamebryo2.2/corelibs/nianimation` (the controller/interpolator classes), `nimain` (skinning),
and `src/fallout_shared` (`bsanimgroupsequence.cpp`, `bsanimnotereceiver.cpp`). There is no `src/bssystem/bsanimation`
and no `NiEvaluator` in this binary: Gamebryo 2.2 on PC evaluates through `NiInterpolator::UpdateTransform` directly.

## Largest units

| Unit | Functions | Bytes |
| --- | ---: | ---: |
| `nianimation/nicontrollersequence.cpp` | 52 | 16,112 |
| `nimain/niskinpartition.cpp` | 36 | 10,186 |
| `nianimation/nipathinterpolator.cpp` | 27 | 5,880 |
| `nianimation/nipathcontroller.cpp` | 20 | 5,544 |
| `nianimation/nibonelodcontroller.cpp` | 21 | 5,400 |
| `nianimation/niblendaccumtransforminterpolator.cpp` | 19 | 5,101 |
| `src/fallout_shared/bsanimgroupsequence.cpp` | 20 | 4,867 |
| `nianimation/niblendinterpolator.cpp` | 19 | 4,835 |
| `nianimation/nicontrollermanager.cpp` | 40 | 4,739 |

Merged by class: `NiControllerSequence` 59 functions / 20,214 bytes; skinning (instance + data + partition + variants)
59 / 17,862; `NiControllerManager` 34 / 5,547; blend interpolators 24 / 6,378.

## Frame path

```
Main_OnIdle -> UpdateAnimationsAndEffects      0x0086fc60
 -> ProcessLists::(Parallel)UpdateAnimationScenegraph  0x0096c970 / 0x0096c860
    -> Animation_UpdateQueuedScenegraph         0x00493930
       -> NiAVObject::Update (NiUpdateData)     0x00a59c90
          -> NiNode::UpdateSelectedDownwardPass 0x00a5ded0
             -> NiAVObject::UpdateTimeControllers 0x004eff50
                -> NiControllerManager::Update  0x00a2e220
                   -> NiControllerSequence::Update 0x00a34ba0
                      -> SetInterpsWeightAndTime    0x00a32290
                         -> NiBlend*::BlendValues   0x00a40c10
                            -> NiTransformInterpolator::Update 0x00a3fdb0
                               -> writes NiAVObject::m_kLocal
```

Per-actor state advances in `TESObjectREFR::UpdateAnimation` (`0x00567050`) → `Animation::Update` (`0x00491180`,
**9,672 bytes**), which scales by `g_timeGlobal.GetTimeMult() * m_fGlobalTimeMultiplier` and calls
`NiNode::Update`.

## Blending and transitions

`NiControllerSequence::m_eAnimationState` at `+0x44`: `INACTIVE` 0, `ANIMATING` 1, `EASEIN` 2, `EASEOUT` 3,
`TRANSSOURCE` 4, `TRANSDEST` 5, `MORPHSOURCE` 6. `StartSequence` (`0xa34f20`), `StartBlend` (`0xa350d0`) and
`CrossFadeTo` (`0xa351d0`) set the state and the manager re-adds an inactive sequence on `SetState`.

Weights: `SetInterpsWeightAndTime` writes `weight * transition`, ease and time into each blend slot;
`ComputeNormalizedWeights` (`0xa37260`) normalises across priority classes; `BlendValues` (`0xa40c10`) blends
translation and scale linearly and rotation as a hemisphere-corrected weighted quaternion sum.
`NiBlendAccumTransformInterpolator::CalculateValue` (`0xa39f60`) integrates frame-to-frame root motion.

## Skinning runs at draw time

`NiSkinInstance::Deform` (`0x00a855f0`, 3,202 bytes) is called from
`NiDX9ShaderDeclaration_PackUntransformedVB` (`0x00e76770`), i.e. inside vertex-buffer packing, after the scene-graph
update and before the draw — once per frame per skinned draw whose buffer is rebuilt. Partition building
(`CreateInitialBoneSets`, `MakeBoneSets`) is load-time only.

## Text keys and events

`NiControllerSequence::m_spTextKeyData` holds `TimedTextEntry { float time; NiFixedString text; }` at an 8-byte stride.
`NiControllerSequence::Update` dispatches crossed notes through `DispatchByKey` (`0xa41410`) to registered listeners;
the engine's own handler `BSAnimGroupSequence::PlaySounds` (`0x004eef00`, 2,668 bytes) scans keys for `"Sound: "`,
`"Enum: StopSounds"` and `"Enum: HitShader"`. Group/action metadata is parsed by `TESAnimGroup` from key prefixes.

## Save compatibility — animation state is saved

`BSAnimGroupSequence::SaveGame` (`0x004efc90`) writes, per playing sequence: absolute key time
(`m_fSequenceOffset + currentTime`), the animation state (1 byte in the form-buffer path), `m_fLastTime`,
`m_fWeightAdjustedLastTime`, `m_fDestinationFrame`. `GetSequenceSaveSize` (`0x004efaa0`) is **20 bytes**, or 24 before
save version `0x71`; `LoadGame` (`0x004efbc0`) reverses it. The floats, their order and the state width are therefore
save-visible and must be bit-identical.

## Blockers

- **Layouts and vtables**: `NiControllerSequence` 0x74 with a pointer-bearing 0x44 prefix; blend items 0x18 with
  overlapping fields; hard-coded slots such as `(*(vtable+0xdc))` and parent slot `[63]`.
- **One clock**: a single `g_timeGlobal` in seconds, with float32 accumulation order preserved, or blend and ease
  endpoints shift.
- **Sentinels**: `-FLT_MAX` means "channel absent" and drives validity checks in both the controller and the blender.
- **Allocator**: all of it runs through `NiMemObject`/`MemoryManager` (see `ALLOCATOR.md`).
- **`INACTIVE` removal order** is swap-with-last; iteration order decides who writes last into a blend slot.

## What is engine and what is Gamebryo

Engine-visible: `TESObjectREFR::UpdateAnimation`, `Animation::Update`, `ProcessLists` scene-graph update,
`BSAnimGroupSequence` save/load and `PlaySounds`, `TESAnimGroup` metadata, `BSAnimNoteReceiver`, and the frame clock.

Gamebryo-internal: the controller manager, sequences, all interpolators and blend interpolation, transform controllers,
the scene-graph update pass, skinning, and text-key storage.

## Takeaway

The x64 tree already decodes `NiControllerSequence` track tables, matches KF targets to NIF nodes and samples
transform channels. What is missing is exactly the Gamebryo-internal runtime: a 64-bit controller manager and sequence
state machine, blend normalisation, the controller→interpolator→`m_kLocal` apply pass driven by one clock, and the
20/24-byte `BSAnimGroupSequence` save record reproduced byte for byte.
