# Architecture decisions

Date: 2026-12-01. These supersede the open questions in `ROADMAP.md` and `ABI_AUDIT.md`.

## Process model

One 64-bit process. Every hot path — game loop, streaming, AI, script VM, renderer
submission — is native x64. No in-process x86 emulation and no 32-bit build path;
emulation holds 60 Hz only in theory, and a second 32-bit configuration abandons
the port.

## Physics: Havok 7.1 stays, in a sidecar

Do not replace Havok. The shipped `Havok.dll` is 32-bit and cannot be mapped into
the x64 process, so physics runs in a dedicated 32-bit host that loads the retail
binary unchanged. The boundary carries only what a step needs: shape and body
descriptors on the way in, transforms and contact events on the way out, through a
double-buffered shared-memory ring, stepped on its own thread. Budget: 0.1–0.3 ms
per frame, no serialization of bulk data.

Acceptance is a stepped world whose body transforms match the 32-bit reference run
for N frames. "Feels right" is not a gate.

Reusing the shipped binary as-is is also the legally safest option: no derivation
of Havok code is required.

## Modding

- **Data mods** (ESP/ESM/BSA/NIF) already work: the port parses the formats itself.
  Nothing in this design changes them.
- **Native plugins** need a new, versioned x64 ABI: opaque form handles, event
  subscriptions (load, activate, hit, frame), and an explicit hook table. Never
  expose `FormBase` or any engine layout — that is how the original ecosystem broke
  on every patch.
- **Old 32-bit NVSE DLLs cannot load in this process.** Modding support means a new
  plugin ecosystem, not binary compatibility with the old one. Say so plainly in
  any compatibility claim.

## Rendering

D3D11, with the existing SM2 shaders translated once. D3D9 is obsolete and
32-bit-bound in practice; D3D12/Vulkan would cost months for content authored for
SM2. D3D11 gives multithreaded submission and the headroom needed without
re-authoring assets.

## Script extender: NVSE commands live in the executable

NVSE cannot be loaded as a module: it is 32-bit and its function is to patch
addresses that do not exist in an x64 image. The chosen approach is to **integrate
the NVSE command surface directly into the executable** — command implementations
are compiled into the game, registered in the script VM's command table, and
exposed to scripts by name. No external script-extender DLL, no separate process.

- Port order: script VM, then the command registry, then commands by dependency
  class. Pure logic (math, strings, arrays, form queries) ports directly; commands
  that call engine internals are rewritten against the port's API.
- Acceptance is a named list of popular mods, not "NVSE compatible". A first pass
  of roughly 150–250 commands is the target; full parity is a long tail.
- Plugin DLLs (JIP, MCM-style mods) still need the versioned x64 ABI described
  above. Commands are in-process; plugins are a separate question.
- Check xNVSE's licence before reusing any implementation. Read it as reference
  until that check is done.

## What these decisions rule out

In-process x86 emulation, a 32-bit build configuration, replacing Havok, and binary
compatibility with 32-bit plugins. Each of those is a deliberate trade, not an
oversight.
