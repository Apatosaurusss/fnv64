# Rendering path

There is no `nirenderer`/`nid3d*` directory in this tree. The Direct3D 9 backend is split across
`src/gamebryo2.2/corelibs/niconsolerenderer/` (the `NiDX9*` implementation), `src/gamebryo2.2/corelibs/nimain/`
(base classes), `src/bsshader/` (Bethesda's shader/pass/batch layer), and two large staging units holding the
buffer managers and the device creation code.

## Largest units

| Unit | Functions | Bytes |
| --- | ---: | ---: |
| `src/bsshader/shadowlightshader.cpp` | 59 | **168,661** |
| `src/gamebryo2.2/corelibs/niconsolerenderer/niconsolerenderer.cpp` | 204 | 61,936 |
| `src/bsshader/lighting30shader.cpp` | 36 | 30,760 |
| `src/staging/blk_00e80000_o2.cpp` (VB/IB managers, texture, shader decl) | 176 | 23,232 |
| `niconsolerenderer/nid3dshaderconstantmap.cpp` | 38 | 20,938 |
| `src/staging/blk_00e60000_o2.cpp` (device creation, present, implicit buffers) | 120 | 18,343 |
| `nimain/nishaderconstantmap.cpp` | 10 | 16,156 |
| `niconsolerenderer/niconsolepersistentsrctexturerendererdata.cpp` | 70 | 9,458 |
| `niconsolerenderer/nid3dpass.cpp` | 53 | 8,729 |

`nimain/nirenderer.cpp` is only 6 functions / 1,850 bytes: the interface unit, not the backend.

## Device creation

Late-bound, as `PLATFORM.md` noted — only `D3DPERF_SetOptions` is imported from `d3d9.dll`.

- `InitD3D9CreateFunctions` `0x00e69410` loads `D3D9.DLL` and resolves `Direct3DCreate9Ex` and `Direct3DCreate9`.
- `NiXenonRenderer_CreateDirect3D9` `0x00e69460` creates the instance (Ex path first, plain second).
- `NiXenonRenderer_Create` `0x00e72e60` (2,122 bytes) fills the 56-byte present parameters through
  `InitializePresentParams` `0x00e6bf50` (back-buffer count clamped to 1–3), calls `CreateDevice(Ex)`, then
  `InitializeDeviceCaps` `0x00e6c240` (rejects devices with fewer than two texture stages, records shader versions).
- `PresentFrame` `0x00e7ccd0` is 29 bytes: `Present(0, 0, 0, 0)`.

## Frame chain

```
Main::DrawWorld                0x008706b0
└─ Main::DrawWorldStandard     0x00870bd0
   ├─ DrawWorld_DrawScene      0x00873200
   │   ├─ NiNode::OnVisible / culling   0x00a5dbe0
   │   ├─ BSShaderUtil_AccumulateScene  0x00b6bee0
   │   └─ BSShaderUtil::SetRenderCamera 0x00b6c0d0
   │        └─ BSShaderAccumulator::FinishAccumulating_Standard 0x00b665a0
   │             └─ BSBatchRenderer_RenderNextRenderPass 0x00b9a120
   │                  └─ BSBatchRenderer_RenderPassImmediately 0x00b994f0
   │                       └─ NiDX9Renderer_Do_DrawPartition 0x00e6d310
   │                            └─ DrawIndexedPrimitive
   ├─ Main::DrawWorld_DoDepth   0x00875e40
   ├─ DrawWorld_ImageSpace      0x00875fd0
   └─ DrawWorld_End             0x00876850
```

Traversal does **not** draw: culling feeds passes into `BSShaderAccumulator`, and `BSBatchRenderer` draws after
`SetRenderCamera` and `FinishAccumulating`.

## Shaders

Bethesda's path compiles HLSL at run time from data files:

- `BSShader::CompileVertexShader` `0x00be0fe0` and `CompilePixelShader` `0x00be1750` call `FileFinder::GetFile`, then
  `D3DXCompileShader`, then `CreateVertexShader`/`CreatePixelShader`, and cache the bytecode as `.vso`/`.pso`.
- Sources live in BSA or loose `Data` (`lighting\1x\v\NoLighting.v.hlsl`, `distanttree\DistantTree.v.hlsl`, …);
  shader packages are `Data\Shaders\shaderpackageNNN.sdp`.
- Constants go through `NiD3DShaderConstantMap` (`0x00e826d0`, `SetDefinedConstant` `0x00e83db0` at 3,496 bytes) and
  then `SetVertexShaderConstantF`/`SetPixelShaderConstantF`.
- Gamebryo also has assembly-shader creators (`NiD3DShaderProgramCreatorAsm`, ~1,200 bytes total) and HLSL creators
  (~2,100 bytes).

## Replaceable versus entangled

**Replaceable as a unit** — roughly 7 KB of clear, signature-level work: DLL resolution and D3D9 instance (242 bytes),
present parameters and caps (1,521), device create/reset (4,345), clear/begin/end/present (717), index buffers (885),
textures and render targets (2,218), vertex-buffer helpers (~2,000).

**Entangled** — the shader and pass layer, and the direct calls that bypass the wrappers:

- `src/bsshader` is ~70 units and ~300 KB; `shadowlightshader.cpp` alone is 168,661 bytes.
- Across `src/`: ~315 direct `SetRenderState`, ~128 `SetVertexShader`, ~127 `SetPixelShader`, ~70 `SetTexture`, 13
  `CreateTexture`, 12 `DrawIndexedPrimitive` call sites.
- `BSRenderState` wraps the device but still calls `g_pkRenderer->device->SetRenderState` directly.
- The engine's own frame-state protocol (`m_eFrameState` 0/1/2/3 and vtable slots `0x17c`/`0x180`/`0x184`) is used by
  `BSRenderedTexture`, `MTRenderingSystem`, `NiLines`, `NiParticles`, `NiTriShape`, so a backend must reproduce it even
  if drawing is reimplemented.

## Consequence for the port

Two routes, with different costs:

1. **D3D9-shaped backend** (a compatible device, or D3D9On12 / vkd3d). Keeps the wrappers and all ~700 direct call
   sites almost verbatim; needs D3D9 `vs_3_0`/`ps_3_0` bytecode and `ID3DXConstantTable` support, or a translator.
   This is the low-risk route to a world on screen.
2. **Native D3D11/12/Vulkan.** Requires translating shader bytecode and constant tables, or rewriting the
   `NiD3DShader`/`BSShader*` layer — i.e. the ~300 KB entangled middle, not the 7 KB wrapper layer.

The minimum backend surface for route 1 is enumerated in the survey: window and swap chain, device and caps,
begin/end/clear/present/reset, surfaces and textures, vertex and index buffers, `DrawIndexedPrimitive`, render states and
samplers, shader creation and constant binding, and D3DX compile/assemble equivalents.
