# Scripting subsystem

Every unit whose source is `tesscript*`, plus the two leaf units the recipe places elsewhere: **17 units, 1,152
functions, 227,314 bytes**. The interpreter core itself is small — **11 functions, 5,994 bytes** at
`0x005e0c60`–`0x005e2730` — because its fetch loop is bound in a staging unit (`src/staging/blk_005e0000_od.cpp`).

## Bytecode and dispatch

Instruction shape (`ScriptRunner::GetNextLine`, `0x005e13a0`): `[u16 opcode][u16 refIndex if opcode == 28]`
`[u16 lineSize][lineSize payload]`.

`ScriptRunner::EvaluateLine` (`0x005e1550`, 3,732 bytes) is a **hybrid**: a `switch` for the flow opcodes
(BEGIN 16, END 17, SET 21, IF 22, ELSE 23, ELSEIF 24, ENDIF 25, REFERENCE_FUNCTION 28, SCRIPTNAME 29, RETURN 30)
and a **40-byte table lookup** for everything else through `GetFunctionByOpcode` (`0x005b1120`, 96 bytes).

Three static tables, all absolute addresses with 40-byte records:

| Table | Address | Entries | Covers |
| --- | --- | ---: | --- |
| `g_scriptBlocks` | `0x0118e2f0` | 38 | BEGIN blocks |
| console commands | `0x0118e8e0` | 206 | opcodes `0x100`–`0x1cd` |
| `g_scriptCommands` | `0x01190910` | 640 | opcodes `0x1000`–`0x127f` |

Each record: `name`, `shortName`, `opcode`, `help`, `requiresRef`, `paramCount`, `params`, **`m_pfnExecute` +0x18**,
`m_pfnCompile`, `m_pfnCondition`, flags. Example: `GetStage` is opcode `0x103a`, index 58, record `0x01191220`,
execute slot `0x01191238`, body `Script::GetStage` `0x005c7070`.

There is **no runtime registration**: the tables are image data; source declares them `extern` and never defines them.

## Objects

| Object | Size | Key fields |
| --- | ---: | --- |
| `Script` (TESForm type 0x11) | `0x54` | `+0x18` header (0x14), `+0x30` `m_data` (SCDA bytecode), `+0x40` owner quest, `+0x44` ref list, `+0x4c` variable list |
| `ScriptLocals` (running state) | `0x14` | master script, flags, action list, local vars, effect data |
| `ExtraScript` (per-reference) | `0x14` | `BSExtraData` + `pScript` + `m_pLocals` |

Creation: `Script::Script` `0x005aa0f0` for the record form; `TESObjectREFR::InitScript` `0x00565730` attaches an
`ExtraScript` to a reference and `Script::GetOrCreateScriptLocals` (`0x005abf60`) allocates the state under
`AutoMemContext(0x15)`. Destruction: `~Script` `0x005aa1a0` → `ClearData` `0x005aa2a0`; `~ScriptLocals` `0x005a8bc0`;
`~ExtraScript` `0x00432040`.

**Persistence is in the main `.fos`, not a sidecar.** `ExtraDataList::SaveGame` (`0x00426a30`) writes extra type `0xD`
as a 4-byte script FormID followed by `ScriptLocals::SaveGame` (`0x005a9db0`): each non-zero local as
`{u32 id | 0x80000000, u32 formId}` for reference variables or `{u32 id, f64}`. Load is the mirror
(`0x005a9f20`); the save size is precomputed by `ScriptLocals_GetSaveSize` (`0x005a94f0`).

## Compilation

Bytecode comes from the ESM. `Script::Load` (`0x005ab9f0`, 889 bytes) parses SCPT chunks: `SCHR` header, `SLSD`/`SCVR`
variables, **`SCDA` → `m_data`**, `SCRO`/`SCRV` references; missing `SCDA` warns and leaves the script inert.

The compiler exists only for console input (`0x005ac400`) and partial/result scripts (`0x005aedb0`); it is not used at
load time.

## Events

No FIFO. Each `ScriptLocals` holds an action-flag word; `Script_SetActionFlag` (`0x005ac750`) ORs a bit keyed by the
acting form (OnDeath `0x10`, OnHit `0x80`, OnStartCombat `0x8000`, OnAdd `2`). `TES::RunScripts` (`0x00455490`) sweeps
enabled quests, the interior cell or grid cells, then the player every frame; actors through
`ProcessLists::RunActorScripts` (`0x00978550`). Delivery enters `Script::Run` (`0x005ac1e0`) →
`ScriptRunManager::Run` (`0x005e2590`, which takes `g_scriptRunLock` at `0x011caedc`) → `ScriptRunner::Run`. Bits are
cleared by `ScriptLocals::ClearActionFlags` (`0x005a8ea0`) after the run. Deferred calls go through
`TaskQueueInterface::QueueScriptFunctionCall` (`0x0087a8b0`) as a 32-byte task.

## Blockers, in order of severity

1. **Three static tables of x86 function pointers at absolute addresses, 40-byte stride.** A 64-bit pointer moves every
   stride, so `&table[i]`, the opcode arithmetic and the condition indexing all change. The table contents are not in
   source.
2. **NVSE-style mods patch this layer by address.** They hook the tables and patch `GetFunctionByOpcode`/`EvaluateLine`.
   Any port that wants script-extender compatibility needs a translated table plus an address shim, or a
   compatibility layer.
3. **x86 layouts with 4-byte pointers** baked into code offsets: `Script 0x54`, `ScriptLocals 0x14`, `ExtraScript 0x14`,
   `ScriptFunctionInfo 0x28`, `ScriptRunner 0xa4`; code reads `this+0x20`, `+0x1c`, `+0xc`, `+8`, `+0x18`.
4. **Function-pointer ABI**: `m_pfnExecute` is `__cdecl` with 8 arguments, invoked from data; 8-byte pointers and the
   x64 register convention break binary compatibility.
5. **Allocator and TLS**: `AutoMemContext(0x15)`, pools 8–596 B, region invariant `ptr >> 24` (see `ALLOCATOR.md`), and
   a TLS block used as script lookup caches.
6. **Save compatibility**: the `0xD` extra block is a 4-byte FormID plus x86 doubles; it must stay byte-identical.
7. **Pointer/FormID aliasing**: `ScriptReferencedObject` holds both `pForm` and `m_uiFormID`, and
   `GetReferencedObject` overwrites the pointer slot from a double-encoded ID. A port needs an explicit 32-bit ID and a
   separate cached pointer.
8. **Bytecode is 32-bit-era**: 16-bit opcode, line size and reference index; unaligned `short*`/`int*` casts into
   `char* m_data`. Third-party `.esp` bytecode must keep working, so the format cannot be widened.

No inline assembly in these units. The expression evaluator (`CExpression::Eval`, `0x00593db0`, 3,492 bytes) lives in a
SpeedTree unit and uses x87 `double` conventions — that is the one place where the float rule in `METHODS.md` matters
directly.

## Consequence

The VM is portable; the **tables and the ABI around them** are the work. A port needs a generated table (names, opcodes,
parameter metadata, and a native function pointer per command) plus a decision about script-extender compatibility,
which is a product decision rather than an engineering one.
