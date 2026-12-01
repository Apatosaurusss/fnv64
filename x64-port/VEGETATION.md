# Vegetation and distant LOD

`src/speedtree` is **34 units, 484 functions, 189,764 bytes** (1.66% of the tree). The ten largest are 87% of it:
`frondengine` 57,441, `speedtreert` 38,932, `idvspline` 14,340, `branch` 11,662, `indexedgeometry` 11,630,
`treeengine` 9,586, plus the non-variant `speedtreert`/`frondengine`/`idvspline`/`leafgeometry`.

## Forms

The x64 `TESLandTexture::init_item` keeps `TNAM` and `GNAM` as 32-bit FormIDs until lookup. It filters missing or
wrong-type grass forms, clears a missing texture-set reference, disables specular on a resolved texture set, and sets
the initialized bit through `FormRegistry`. This replaces the reference's integer-to-pointer staging with typed x64
lookups; callers must remap those FormIDs to the active load order first.

| Form | Type | Size | Serialized data |
| --- | ---: | ---: | --- |
| `TESObjectTREE` | 0x25 | 0x94 | seed array +0x5c, `TreeRecordData` +0x6c (32 bytes), billboard size +0x8c |
| `TESGrass` | 0x24 | 0x68 | `GRASS_DATA` +0x48 (density, slopes, water, height, wave, flags) |
| `BSTreeManager` | 0x20 | | model cache |
| `BSTreeModel` | 0x50 | | per-tree model |
| `BSTreeNode` | 0x130 | | per-reference node, arrays of branch/frond/leaf meshes |

A placed tree is a reference whose base is form type 0x25; the **seed byte lives in extra data**
(`TESObjectREFR::GetSeed` `0x005692d0`), and seed plus reference scale drive `CSpeedTreeRT::Compute`.

## Runtime

`BSTreeManager::CreateTreeForReference` (`0x00664f50`) looks up the model by tree form and seed, calls
`BSTreeModel::InitFromBase` (`0x0066ac40`) → `CSpeedTreeRT::LoadTree` (`0x00b05420`) → `CTreeEngine::Parse`
(`0x00b2b550`) → `CSpeedTreeRT::Compute` (`0x00b044a0`), then builds branch, leaf and billboard geometry
(`0x00667470`, `0x00668500`, `0x00669500`).

The renderer is ordinary: `BSTreeNode` derives `BSFadeNode` and owns `NiTriBasedGeom` arrays, drawn by the shared
accumulator and batch renderer. Textures come from `Textures\Trees\Branches|Leaves|Billboards`.

**Gap**: `BSTreeModel::CreateInstance(float)` is vtable slot 3 and matches no function in `units.json`; the geometry
builder exists as `TreeBuild::Model::CreateTree` (`0x00669fd0`). A port supplies that glue.

## The licensing problem

SpeedTree is **proprietary middleware, statically linked**, and the only reconstructed copy is in this tree. The
repository's CC0 covers the contributors' work and explicitly grants nothing in SpeedTree or its code. A port that
ships `src/speedtree` is shipping a derivative of IDV's engine; the options are a SpeedTree licence, or a clean-room
replacement of the `.spt` parser and geometry engines.

That makes vegetation the second-largest third-party risk after Havok — and unlike Havok, there is a way around it.

## Distant LOD is not SpeedTree

| Kind | Format | Path |
| --- | --- | --- |
| Object block | **NIF** | `Data\Meshes\Landscape\LOD\<World>\Blocks\<World>.Level<L>.X<X>.Y<Y>.NIF` |
| Distant tree block | **custom binary** `.DTL` | `...\Trees\<World>.Level<L>.X<X>.Y<Y>.DTL` |
| Tree type list | 0x20-byte records | `...\Trees\TreeTypes.lst` |
| Atlas | DDS | `Data\Textures\Landscape\Trees\TreeDeadLOD.dds` |

`.DTL` is small: `u32` group count, then per group `u32` type, `u32` count, then `count × 0x20` records of a `NiBound`
plus four `u32`s. Instances are drawn through `BSDistantTreeShaderProperty` instancing. Object blocks are NIF and
therefore need a real NIF→scene builder, which the current inspector is not.

**This is the cheap path to an exterior with vegetation**: instanced distant trees and billboards, no IDV engine.

## Grass

`TESTerrainLODManager_UpdateGrass` (`0x0057d0a0`) → `UpdateGrassForCell` (`0x0057d4f0`) → `CreateGrass` (`0x0057de00`),
which samples land density, slope and water state on a 16×16 grid, then `PopulateGrassInstances` (`0x00b62de0`) fills a
tall-grass group with cached geometry. Grass is NIF instancing plus a shader, not SpeedTree.

## Deferral — the switches already exist

| Switch | Default | Effect when off |
| --- | ---: | --- |
| `BSTreeManager::bEnableTrees` `0x011d5ce8` | 1 | `CreateTreeInstance` returns null, per-tree updates skip |
| `bUseDistantTrees` `0x011d8680` | 1 | distant tree blocks never load |
| `bUseDistantObjectBlocks` `0x011d869c` | 1 | distant object blocks never load |
| `bDrawShaderGrass` `0x011ca4f0` | 1 | `UpdateGrass` removes all grass and returns |

Minimum to keep for a first slice: form types 0x24/0x25 registration and `LoadForm` (about 10.7 KB), the reference
construction path, and the extra-data seed if saves are in scope. With trees off, a few stubs remain: the manager
constructor touches SpeedTree globals, `BSTreeManager::Update` calls `CSpeedTreeRT_SetTime`/`SetCamera`, and
`RemoveAllGrass` still runs.

## Recommended order

1. Cells, terrain and static NIF with collision.
2. Distant object blocks (NIF) and `.DTL` instanced trees — no SpeedTree.
3. Grass (NIF instancing).
4. Real SpeedTree trees last, and only with a licence or a clean-room engine.

Deferred scope is roughly **284 KB (2.5%)** of vegetation runtime, of which the IDV runtime is the part that cannot be
shipped without a licence.
