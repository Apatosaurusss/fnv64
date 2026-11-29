# Method borrowed from the other Fallout: New Vegas ports

Two of the projects in this space have solved parts of the same problem, and both are GPL-3.0. Their **code** cannot
come into this repository — CC0 output cannot be relicensed from GPL input, and their clean-room rules would refuse
this tree anyway, since it is decompiled code. Their **methods** can be read, and three of them are better than what
this project was doing. Recorded here with sources so a later contributor can check the reasoning.

Read on 2026-11-29:

- `slaterain/nv-rs` — `CONTRIBUTING.md` (the contribution rules and the native-code process)
- `LootJunkieAzza/NVForever` — `CONTRIBUTING.md` (clean-room rules, parity lab), `docs/development.md` (layers, capture
  tools, `fnvtool`)

## Adopted

### 1. The reference stays, and it is the oracle

nv-rs keeps every translated function and registers native rewrites **at the same address**, so "the translation
stays, as the reference the native code is tested against". About 48,000 functions are translated and about 2,100 have
a native rewrite.

This project already had the differential harness, but this makes the rule explicit: a ported function never replaces
the reference. The reference translation unit keeps building, and the port is compared against it. Deleting the
comparison after a port "passes" throws away the only oracle there is.

### 2. Float precision is a rule, not a detail

From nv-rs, verbatim:

> For floating-point maths: plain `f32` in code only the main thread runs; in code other threads run, `f64` rounded to
> `f32` wherever the original stores a float.

and, for float-to-integer conversion, `x87::fistp_chop` rather than a cast.

The reason is this project's own reference: it is x87. The 80-bit register keeps intermediate precision that SSE does
not, so `f32` arithmetic reproduces the reference only where every operation stores to a float. `IntersectRayTriangle`
came out bit-identical because each step stores, but that is a property of that function, not a guarantee. Any ported
function that runs off the main thread, or keeps a long expression in registers, needs `f64` intermediates rounded at
the stores. The differential harness is what proves which rule applies to a given function.

### 3. Prove the tests can fail

nv-rs requires four **planted faults** per native pull request: break one compare, bound or offset in the native code,
watch the expected test fail, put it back, and list which test caught which fault.

A differential corpus that passes proves nothing until it has been shown to fail on a defect. This is cheap here - the
corpora are already built - and it should be done for every port from now on.

Done for the ray/triangle port on 2026-11-29: changing `result.u < 0.0f` to `result.u <= 0.0f` (rejecting the `u == 0`
boundary) produced **8 hit mismatches in 3,046 cases**, all on the exact-boundary inputs; reverting restored 0. That is
the standing bar for a new port: a named corpus, a planted fault, and the fault caught.

### 4. Mark provenance at the function

nv-rs marks every translated function `// Translated from 007b5400 (decompiled, FalloutNV.exe 1.4.0.525)` and every
native one `// Typed from 00a6db50`. It also rejects decompiler automatic names (`FUN_`, `DAT_`) in favour of
addresses, in a repository-hygiene test.

This tree already has the `// src: EXE 0x00a7b610` convention from `README.md`. Ported functions should carry the same
address in the port file, which is what `segment_point`, `intersect_ray_triangle` and the path helpers now do.

### 5. Never invent behaviour; leave it out and say so

Both projects say it. It is why `IntersectRayTriangle` waited for `ComputePositionAtTime` to be proven rather than
assuming `t * direction`, and why `0x00ec7c6b` was left unported until the probe showed it is not a function.

## Read but deliberately not adopted

### Lifting the whole executable, then replacing functions

nv-rs and both MIT projects start from a lifter that translates every function, then rewrite natively. That gets a
running game early. It is not this project's goal: a lifted build keeps a 32-bit guest address space, and nv-rs lists
"lift the 4 GB memory limit" as **future** work with 2,100 of 48,000 functions native. The reason for this port is the
64-bit data model and the memory ceiling, which a lifted guest cannot provide. Adopting the bootstrap would produce a
runnable baseline that still has to be replaced function by function — the current plan with more machinery.

### Spec-notes-first clean room

NVForever requires behaviour to be written down in tagged `spec-notes/` before any code, with `[documented]`,
`[observed]` and `[hypothesis]` labels, and refuses to look at decompiled code at all. That is the right discipline for
a clean-room reimplementation, and the wrong one here: this repository's ground truth **is** the reconstructed source,
byte-identical to the executable. The equivalent discipline is the one already in use — the recipe, the differential
harness, and leaving anything unproven out.

### In-game capture and reference frames

NVForever's parity lab records goldens from the running game and compares frames. This project does not run the game
for evidence, and should not start: the executable is read for comparison, never executed as a game.

## Licensing, as it affects reading these

| Project | Licence | What this repository may do |
| --- | --- | --- |
| `thetheoryofR/Fallout-NV-MacOS` | MIT | read, and reuse code with attribution |
| `SgtMetz/fnv-web-recomp` | MIT | read, and reuse code with attribution |
| `slaterain/nv-rs` | GPL-3.0 | read for method only; no code into a CC0 tree |
| `LootJunkieAzza/NVForever` | GPL-3.0 | read for method only; no code into a CC0 tree |

CC0 output is one-way: everything here can be read by all four, and nothing GPL can flow back in. If a future
contribution wants to reuse MIT code, it must carry the notice and name the file it came from.
