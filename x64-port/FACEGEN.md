# FaceGen and appearance

`src/fallout_shared/facegen` is **13 units, 317 functions, 69.6 KB**, plus the FaceGen SDK file readers in staging.

## Largest units

| Unit | Functions | Bytes |
| --- | ---: | ---: |
| `facegen/bsfacegenmanager.cpp` | 111 | 28,325 |
| `facegen/bsfacegenanimationdata.cpp` | 43 | 10,385 |
| `facegen/bsfacegenmodel.cpp` | 43 | 9,060 |
| `facegen/bsfacegenmorphdata.cpp` | 26 | 7,347 |
| `facegen/bsfacegenninode.cpp` | 38 | 6,819 |
| `facegen/bsfacegenkeyframe.cpp` | 26 | 4,530 |

## What owns what

| Data | Owner | Where |
| --- | --- | --- |
| four face morph matrices | `TESNPC` | `+0x134` |
| hair, eyes, hair length and colour, head parts | `TESNPC` | `+0x1b8`, `+0x1bc`, `+0x1d8`, head-part list |
| face scene nodes and texture | `TESNPC` | `NiPointer` fields |
| race defaults, mean face, body/head part models and textures | `TESRace` | `m_kBodyPartModels[2][8]`, `m_kHeadPartModels[2][3]` |
| model cache, coordinate basis, default textures | `BSFaceGenManager` | singleton `0x011d59e8` |

NPC record fields that drive it: `FGGS`/`FGGA`/`FGTS` (geometry and texture coordinates), `PNAM` (head parts),
`HNAM` (hair), `LNAM` (hair length), `ENAM` (eyes), `HCLR` (hair colour), `RNAM` (race) and `ACBS` (sex and flags).

## Building a face

1. `TESNPC::Load` (`0x00602190`) reads the fields; `GetFaceGenCoords` (`0x00603ad0`) blends race mean coordinates with
   the NPC's offsets through `BlendFaceGenCoordinates` (`0x00652af0`).
2. `ModelLoader::QueueHead` → `TESNPC::InitHead` (`0x00607370`) asks the race for a head.
3. `TESRace::CreateFaceGenNodes` (`0x00613c50`) builds `BSFaceGenNiNode` objects and collects race means, NPC coords,
   hair, eyes and head-part models.
4. `BSFaceGenManager::CreateFaceGenHead` (`0x00654720`) loops parts 0–7: `GetOrCreateFaceGenModel` (`0x00651b50`) builds
   `.egm`/`.nif`/`.tri`/`.egt` names and checks the model cache; `LoadModelMesh` loads the base NIF, reads the `.tri`
   and builds `BSFaceGenMorphDataHead`; `ApplyMorphs` (`0x0065a970`) applies signed-short vertex deltas from the `.egm`
   weighted by the coordinate matrices.
5. `PrepareHeadForShaders` (`0x00655fa0`) loads the `.egt`, blends symmetric/asymmetric palettes into the skin texture and
   writes the hair tint.
6. `TESNPC::AttachHead` (`0x00607420`) attaches to the head bone and hides hair, hat hair or ears per equipment.

Per frame, `BSFaceGenNiNode::UpdateMorphing` (`0x00663510`) drives expressions, phonemes and modifiers.

## Library boundary

**FaceGen is statically linked, not a DLL.** The import table has no FaceGen entry; the SDK is compiled into the
executable. The boundary a port can replace is the file-format layer, all in a staging unit:

| Reader | Address |
| --- | ---: |
| `.egm` (`FREGM002`) | `0x00aafc80` |
| `.egt` | `0x00ab2640` |
| `.tri` (`FRTRI003`) | `0x00ab5ec0` |
| `.tri` writer | `0x00ab7f40` |

Everything named `BSFaceGen*` is game-side wrapper code. Data files (`.nif`, `.egm`, `.egt`, `.tri`, `.dds`, `.ddx`) come
from the game's data, never from the repository.

## Biped and armour

`BipedAnim` is `0x2b4`: root node, five named bones, and 20 object slots plus their previous state. Race body parts are
selected through `TESRace::GetPartModel` (`0x006151f0`) → `GetBodyPartModel` (`0x00613a20`), with opposite-sex fallback.
Armour attaches through `TESBipedModelForm::AddToBiped` (`0x00480bd0`) → `BipedAnim::SetBipedPart` (`0x004abad0`), which
also removes conflicting race parts; `LoadBipedParts` (`0x004ac1e0`) later loads and binds the models.

## Save state

The face block is written when change flag `0x800` is set: the four matrices, hair and eye FormIDs, hair length and
colour, and the head-part list (`TESNPC::LoadGame` `0x00609220`, `SaveGame` `0x00608f00`). Race, sex and class live in
their own change blocks.

**One gap to verify before save writing**: `TESNPC::GetSaveSize` (`0x00608da0`) accounts for the `0x200` and `0x400`
blocks but not visibly the variable `0x800` face block. A writer must not trust that size until it is checked against a
real save.

## Blockers and what can wait

- Absolute singletons (`0x011d59e8` manager, model loader, data handler, player), FaceGen allocator contexts
  (55/56/57), vtable slots, and PDB-vs-reconstructed size disagreements that are large here — `BSFaceGenManager` is
  `0xdbc` in the PDB and `0x11a4` reconstructed.
- The renderer: `PrepareHeadForShaders` needs shader properties, textures and `.dds` creation that the x64 target does
  not have yet.

**Appearance can be deferred for a first playable slice**, with two conditions: keep parsing and storing the NPC face
fields, and round-trip the `0x800` save block even while unused, so saves stay valid. The face mesh, morphs, tint and
facial animation can all start stubbed. The biped skeleton and armour attachment are harder to defer because inventory,
weapons and animation depend on them.
