# World and cell loading

The path from a WRLD/CELL record to a reference standing in a loaded cell. Addresses from `build/units.json`; the
reference tree addresses most fields as `this + 0xNN`, and those offsets are listed because a port has to replace them,
not copy them.

## Cells and worldspaces

`TESObjectCELL` is PDB `0xb0` but the live object is `0xe0`: `+0x24` flags/form data, `+0x28` extra data, `+0x48` cell
data pointer, `+0x4c` `TESObjectLAND*`, `+0x80` spin lock, `+0xac` reference list (`BSSimpleList`), `+0xc0`
`TESWorldSpace*`, `+0xc4` loaded-cell runtime block, `+0xd4` portal graph.

`TESWorldSpace` is `0xec`: `+0x30` cell map, `+0x34` persistent cell, `+0x3c` terrain manager, `+0x50` fixed persistent-ref
map, `+0x60` mobile persistent-ref list, `+0xa0`/`+0xa8` min/max coordinates.

| Function | Address | Size | Role |
| --- | ---: | ---: | --- |
| `TESObjectCELL::Load` | `0x005422d0` | 2,633 | EDID, OBND, FULL, DATA, XCLC, XCLL, XCLW, LTMP, LNAM, X* extras |
| `TESObjectCELL::LoadTempDataFromFile` | `0x00550500` | 899 | walks child REFR records, calls `TESDataHandler::ConstructObject` |
| `TESWorldSpace::Load` | `0x00583560` | 2,883 | DATA, OFST, XEZN, CNAM, NAM1–NAM4, NAMW/P/D/M/O/S/Z/0/9 |
| `TESWorldSpace::LoadCell` | `0x00585b30` | 717 | load a cell by grid X/Y |
| `TESWorldSpace::UnLoadCell` | `0x00585e00` | 210 | queue an unload |

**`TESObjectCELL::Load` does not load references.** REFR children are constructed by `LoadTempDataFromFile` through
`TESDataHandler::ConstructObject`.

## Reference placement

`TESObjectREFR`: `+0x20` base object, `+0x24` angle (3 floats), `+0x30` position (3 floats), `+0x3c` scale, `+0x40` parent
cell, `+0x44` extra data.

```
ConstructObject                      0x00467bd0
 -> TESObjectREFR::CreateReference    0x00564480   (allocates MobileObject/Character/projectile by type)
 -> LoadForm                          fills base object and DATA (rotation + position)
 -> TESObjectREFR::InitItem           0x0055d760   validates position, rotation, scale, actors
 -> TESObjectCELL::AddReference       0x00548230   (persistent: lock, prepend to +0xac, persistent map)
                                                   (non-persistent: SetParentCell +0x40, then prepend)
 -> AttachReference3D                 0x00548880   or ModelLoader_QueueReference 0x00444850
```

The reference list is `this + 0xac`, prepended through `FUN_005ae3d0`. Persistent references also enter the worldspace
fixed map (`+0x50`) or mobile list (`+0x60`). Attached references register in `BGSLoadedReferenceCollection`
(`0x00526f20`); the cell's loaded-data block (`+0xc4`) holds the ref-to-id map.

### REFR extra-data fields carried by the x64 reader

The annotated `TESObjectREFR::Load` lives in `src/fallout_shared/tesobjectrefr_ctx2_variant.cpp` (`@fnv 0x0055af90`);
`build/units.json` binds that address to `TESObjectREFR_LoadProxy`. This variant reads NAME, XSCL and DATA itself, then
delegates XESP, XOWN and XRNK to `ExtraDataList::Load` (`0x004144a0`). The x64 reader retains XESP's enable-parent ID,
XOWN's 32-bit owner FormID and XRNK's signed rank as fixed-width data. The owner can be resolved on demand through the
live `FormRegistry`; the REFR retains only the serialized ID, so deletion naturally makes later lookups return null.
NAME is also stored as a FormID. `resolve_base` performs an on-demand registry lookup and checks the type against the
reference class hierarchy's TESBoundObject-derived types, matching the original loader's `dynamic_cast` gate. Neither
link caches a native pointer, so deletion naturally makes a later lookup return null. This is lookup support; the x64
data-handler still does not load and construct the complete linked world. The REFR reader does not copy
the original 32-bit `ExtraOwnership` / `ExtraRank` layouts. One variant ambiguity remains: PDB labels `0x004198a0`
`ExtraDataList::SetRank`, while the local body at that address describes `ExtraTeleport`; the port retains only XRNK's
wire integer until that target type is resolved. XOWN/XRNK use `ReadChunkInt` semantics: short chunks keep
zero-filled trailing bytes; oversized chunks copy three bytes and zero the fourth, as `TESFile::GetChunkData`
(`0x00472890`) does. Unit cases check decode, the x64 object's fields, reset, and both chunk boundaries.

## Cell buffer and grid

`TES` (`0xc4` bytes) owns the grid and the buffers: `+0x08` grid array, `+0x24`/`+0x28` current grid X/Y, `+0x2c`/`+0x30`
queued X/Y, `+0x34` interior cell, `+0x38`/`+0x3c` interior/exterior buffers, `+0x40`/`+0x44` their sizes, `+0x88` current
worldspace.

| Function | Address | Size |
| --- | ---: | ---: |
| `TES_ReloadGridCells` | `0x004512c0` | 594 |
| `TES_GridArrayLoad` | `0x00452ff0` | 1,139 |
| `TES_LoadGridCell` | `0x00451a50` | 598 |
| `TES_FreeExteriorBuffer` | `0x00455200` | 294 |
| `TES_ClearOldestBufferedCell` | `0x00453a80` | 824 |
| `TES_MoveToEndOfExteriorBuffer` | `0x00455130` | 205 |
| `TES::IsCellBuffered` | `0x004511e0` | 104 |

Load chain: `ReloadGridCells` → grid position → free buffer → `GridArrayLoad` → per cell `TES_LoadGridCell` →
`TESWorldSpace::LoadCell` → `GetCellAtGridPosition` → new cell and `LoadTempDataFromFile` → `AddCellReferences`. A cell
that does not exist is created by `TESDataHandler::CreateExteriorCell` (`0x00461330`). The async path is
`ExteriorCellLoaderTask::Run` → `ExteriorCellLoader_LoadCellData` (`0x00528620`).

Unload: `ClearOldestBufferedCell` → `RemoveCell` → `BGSTerrainManager::UnloadAll` when the exterior buffer empties.

## Terrain and LOD

`TESObjectLAND` is `0x2c`: `+0x20` cell, `+0x24` load state, `+0x28` `LandDataL53*`. `TESObjectLAND::Load` (`0x00534ad0`,
3,981 bytes) reads `VHGT` as one float plus `0x441` signed bytes (33×33), splits it into four 17×17 quadrants at
128-unit spacing, and reads `VNML`, `VCLR`, `BTXT`/`ATXT` and `VTXT` into quadrant arrays. `LoadVerticesIntoArrays`
(`0x00535d00`) is 4,212 bytes; `InitLandscape` `0x00539960`; `Attach3D` `0x005374f0`.

`LandDataL53` holds `NiPoint3**`/`NiColorA**`/`TESLandTexture**` quadrant matrices, height extents at `+0x18`, base
textures `+0x20`, layer textures `+0x30`, height offset `+0xa0`.

`BGSTerrainManager` (`0x3c`) streams distant LOD as NIF chunks: levels at `+0x18`–`+0x20`, roots at `+0x04`/`+0x08`, update
at `0x006fca90`, `UnloadAll` at `0x006fce00`. Chunk loading is `BGSTerrainChunkLoadTask::Run` (`0x006fbd00`) and
`BGSTerrainChunk_Attach` (`0x006facb0`); settings come from `Data\LODSettings\<world>.DLODSettings`.

## Navmesh

`NavMesh` (`0x108`): `+0x24` parent cell, `+0x28` vertices, `+0x38` triangles, `+0x58` door portals, `+0xa8` grid,
`+0x104` info. `NavMeshInfo` (`0x5c`) carries the id, parent space, flags, cell key, adjacent infos and connected doors.
`NavMeshInfoMap` (`0x40`) holds the info map and the worldspace-to-cell-key map.

| Function | Address | Size |
| --- | ---: | ---: |
| `NavMesh::Load` (NAVM) | `0x00692950` | 4,634 |
| `NavMeshInfoMap::LoadNavMeshInfoMap` (NAVI) | `0x006b5d80` | 1,542 |
| `NavMeshCollection::GetNavMeshAt` | `0x00464f60` | 96 |
| `TES_GetNavMeshInfoMap` | `0x0045af00` | 174 |

NAVM `DATA` is a 0x18-byte header (parent cell FormID, vertex/triangle/edge/cover/door counts) followed by `NVVX`,
`NVTR`, `NVGD`, `NVDP`, `NVCA`, `NVEX`.

## Dependencies and 32-bit blockers

Globals: `g_TES` `0x011dea10`, `g_dataHandler` `0x011c3f2c`, `g_TESSaveLoadGame` `0x011de45c`, the current worldspace
`0x011c3f34`, the loaded-reference collection `0x011c95c8`, the cell under construction `0x011c3f30`.

Blockers, all observed in the reference:

1. **Opaque, overlapping layouts addressed as `this + 0xNN`** — `TESObjectCELL` 0xb0/0xe0, offsets at `+0x4c`, `+0xac`,
   `+0xc0`, `+0xc4`.
2. **Pointers narrowed to 32 bits** — `SetAt(key, (unsigned int)apCell)`, `DoorRef = (unsigned int)pdoor`,
   `SetAt(..., (unsigned int)pnewInfo)`.
3. **4-byte-pointer containers** — `BSSimpleList<TESObjectREFR*>` at `+0xac`, `NiTPointerMap` at `+0x30`, ref-to-id maps
   in the `+0xc4` block.
4. **Hard-coded vtable slots** — `(*vtable)[0xdc/4]`, `[0x1d0/4]`, `[74]`, plus `__thiscall`/`__fastcall` shims.
5. **`PlacedObjectInfo` copied as a 0x1c-byte blob containing a pointer** (`memcmp(..., 0x1c)`), while the saved DATA is
   a 0x18-byte position+rotation pair.
6. **LAND quadrant matrices are raw `T*` arrays** with hard-coded 4×0x121 and 33×33 geometry.
7. **Navmesh containers are x86 pointer maps.**
8. **World code depends on Gamebryo/Havok objects** — scene nodes, `bhkWorld`, `ModelLoader` — with 32-bit vtables.
9. **Allocator and ownership** — `FormHeap`, `MemoryManager`, `ScrapHeap`, `FNV_AllocateBuffer(0x9b0)` with 32-bit
   sizes; x64 ownership is undefined in the reference (see `ALLOCATOR.md`, `ABI_AUDIT.md`).

## Consequence for the port

Cell loading is the first place where four subsystems meet at once: the form model (`ConstructObject`), the file layer
(BSA/ESM), the allocator, and the scene graph. The x64 readers already parse the records; what is missing is the
**runtime side** — a cell object, a reference list, a grid, and a way to attach geometry without Gamebryo. That is why
this belongs in the playable-slice plan only after forms and the allocator, not before.
