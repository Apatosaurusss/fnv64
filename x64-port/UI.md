# Interface: tiles, menus, input

`BGSMessage::resolve_icon_reference` ports the icon-only part of `InitItem`: the INAM FormID resolves as `BGSMenuIcon`
through `FormRegistry`, and a missing or wrong-type form clears the reference. Button-condition initialization remains
unported; callers must remap plugin IDs to the active load order first.

`src/bsmenu` (32 units, 335 functions, 137,767 bytes) plus `src/fallout/interface` (88 units, 2,365 functions, 979,997
bytes) is **1.12 MB — the largest subsystem in the tree**, larger than Havok's user-facing code.

## Largest units

| Unit | Functions | Bytes |
| --- | ---: | ---: |
| `interface/menus/caravanmenu.cpp` | 63 | 83,710 |
| `interface/menus/hudmainmenu.cpp` | 82 | 66,982 |
| `interface/interfacemanager.cpp` | 208 | 60,859 |
| `interface/menus/mapmenu.cpp` | 116 | 50,606 |
| `interface/listbox.cpp` | 174 | 50,282 |
| `interface/menus/vatsmenu.cpp` | 58 | 47,047 |
| `interface/menus/startmenu.cpp` | 174 | 41,166 |
| `bsmenu/font.cpp` | 57 | 40,801 |

A minimum HUD slice would need `bsmenu` tile/tileimage/tiletext/tile3d/font/menu, `interfacemanager`, `menumanager`,
`hudmainmenu` and the first menu subclass.

## Tiles

| Class | Size | Key fields |
| --- | ---: | --- |
| `Tile` | 0x38 | children +0x4, traits +0x10, name +0x20, parent +0x28, `NiPointer<NiNode>` +0x2c, flags +0x30 |
| `TileRect` | 0x3c | +0x38 scissor flag |
| `TileMenu` | 0x40 | +0x3c `Menu*` |
| `TileImage` | 0x48 | +0x38 scale, +0x3c texture, +0x40 shader property |
| `TileText` | 0x4c | width and text offsets |
| `Tile3D` | 0x50 | animation manager, sequence, filename |
| `Menu` | 0x28 | +0 root tile, +0x8 templates, +0x14 modal, +0x20 class |
| `TileShaderProperty` | 0xb0 | texture, tint, alpha, scissor |
| `TileShader` | 0x90 | three vertex and three pixel shaders, pass |
| `InterfaceManager` | 0x478 (PDB) / 0x580 (reconstructed) | menu root +0x9c, active menu +0xd0, rendered menu +0x16c |

Menu XML is parsed by **a hand-written state machine**, not TinyXML: `Tile::ParseFile` (`0x00a01e20`, 3,857 bytes) with
fixed 128-byte tag and 4096-byte value buffers, comment and attribute states, and `&`-prefixed setting constants.
`LoadCompressedXML` (`0x00a1ce70`) is a whitespace/comment stripper, not zlib. `<include>` is resolved by
`Tile::InsertIncludedFiles` (`0x00a02d40`).

Tree construction: `Tile::BuildAndNameTree` (`0x00a031b0`) instantiates tiles and links `pParent`; traits are applied,
then subtype `PostParse`/`CalculateNode` build the `NiNode`s. A `TileMenu` with trait `0xFA4` resolves its `Menu` by
class id and registers as the root.

## Menus

A single `MenuSystem` singleton (`0x011d8d54`) holds an 84-slot array (`0x011f3508`) indexed by `menu id − 1001`, with a
separate visibility byte array (`0x011f308f`). `MenuManager::CreateMenuByClass` (`0x0071e420`, 3,616 bytes) is a switch
over 1001–1084. Templates are per-menu, not global.

Per frame: `Main::OnIdle` → `Interface::Idle` → `InterfaceManager::Idle` (`0x0070c4a0`, **10,068 bytes**) for input, then
`LastMinuteUpdate`, `Tile::UpdateAll`, and on the draw side `Interface::Accumulate` → `InterfaceManager::Accumulate` →
the same `BSShaderAccumulator`/`BSBatchRenderer` chain as the world. Rendered menus take the `MenuMgr::RenderMenu`
route through `BSRenderedTexture_Start(7)` and `DrawInterface_Screen`.

## UI does not call D3D9

A search of `src/bsmenu` finds **no direct D3D9 call sites**: tiles become Gamebryo scene-graph objects (`NiTriShape` +
`TileShaderProperty` + shader id `0x20`) and are drawn by the batch renderer like any other geometry. The D3D9 surface
is reached through `TileShader::SetupMaterial` → `PassShader::ApplyToRenderer` → `SetVertexShader`/`SetPixelShader`/
`SetRenderState(0xAE for scissor)`.

That is good news for the port: with a D3D9-shaped backend (`RENDERER.md`) the interface layer works almost unchanged.

## Input

`InterfaceManager::Idle` polls mouse axes and buttons and key state, hit-tests menus, and dispatches to the frontmost
menu's `HandleKeyboardInput` (vtable slot 12) or `HandleControllerInput` (slot 15). Gameplay interception is explicit:
`Main::OnIdle` sets a menu-mode flag and skips world, player and process updates while it is set, and player input checks
`!Interface_IsInMenuMode()` itself.

## Blockers

Absolute singletons (`0x011d8d54`, `0x011d8a80`, `0x011f3508`, `0x011f3510`, `0x011f308f`, XML cache `0x011f34e0`), the
32-bit allocator and its tile free-lists, raw vtable slots (`vf30`, `[15]`, render-state slot 26) and x86 sizes
throughout. `InterfaceManager` even disagrees with its own PDB size (0x478 vs 0x580), so the reconstructed layout cannot
be trusted field-for-field.

The renderer is the real dependency: per `RENDERER.md`, route 1 (a D3D9-shaped backend) keeps this layer nearly verbatim;
route 2 would require rewriting the shader/pass layer the tiles sit on.
