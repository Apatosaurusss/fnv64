# Proving an unnamed alias or constant

Several reconstructed functions call CRT routines whose only name in the tree is an address: `FUN_00ec7750`,
`FUN_00eca7f4`, `DAT_011acfbc`. Which function or value they really are decides how a port must behave, so a guess is
not good enough.

## The recipe already answers most of it

Every unit in `build/units.json` has a `symbols` object mapping a decorated name to an address. The same address is
often bound under more than one name, including its real CRT name, because different units reached it through
different declarations. Inverting the whole recipe gives, for the addresses this project has needed:

| Address | Bound names | Proven identity |
| --- | --- | --- |
| `0x00ec7750` | `_strstr`, `?strstr@@YAPADPADPBD@Z`, `_xStrstr`, many `FUN_00ec7750@owner` | `strstr`: a string search taking two strings |
| `0x00ec7690` | `_strchr`, `__strchr`, `_FNV_StrChr` | `strchr`: takes a string and a character |
| `0x00eca7f4` | `_toupper` | `toupper` |
| `0x00ec65a6` | `_strcpy_s`, `__strcpy_s`, `?strcpy_s@@YAHPADIPBD@Z` | `strcpy_s` |
| `0x01013444` | `_kBackslash`, `?DAT_01013444@@3QBDB`, mangled literal `??_C@_01KICIPPFI@?2?$AA@` | one character: `\` |
| `0x010a4334` | `_kDataPrefix` | the `Data` prefix; length known from its call sites (5), bytes not bound |
| `0x011acfbc` | `?DAT_011acfbc@fnv_00afd4e0@@3PAY09DA` | `char[6][10]`, contents unknown |

The mangled literal form is itself evidence: `??_C@_01...` says the object is a one-character string, which matches
`kBackslash` and rules out a longer prefix.

## Where the recipe is not enough

| Address | Status | Consequence |
| --- | --- | --- |
| `0x00eccbdc` | only `_FUN_00eccbdc` | called as `(path, size)` by `NiPath_GetCurrentWorkingDirectory`; treat as unproven until a differential run |
| `0x010a2564` | only `str_010a2564` | compared with `strnicmp(..., 2)` before a UNC skip, so two characters; the value is not bound |
| `0x011acfbc`, `0x010a4334` contents | layout only | do not copy the bytes; port the function that uses them only with a differential run |

## The rule

1. Look the address up in the inverted `symbols` map. If a real name is bound, the port calls the standard function and
   records the address beside it.
2. If only `FUN_`/`DAT_` names exist, do not port yet. Either run a differential check (see
   `tests/differential/README.md`) or leave the function in the reference tree.
3. Never infer behaviour from a call site alone: `Path_IsRelative` looks like a lower-case comparison until you notice
   it compares against `'A'..'Z'`, which makes the alias `toupper`. The named binding and the differential run agree,
   and the earlier reading was wrong.

## Reproducing the map

```powershell
python -c "import json;r=json.load(open('build/units.json'));m={};[m.setdefault(a,set()).add(n) for u in r['units'] for n,a in (u.get('symbols') or {}).items()];print(*sorted((k, sorted(v)) for k,v in m.items() if '00ec7' in k), sep='\n')"
```

The x64 path port was checked against names from this table: `strstr`, `strchr`, `toupper` and `strcpy_s`, with the
differential harness confirming the behaviour on 160 inputs.

## Census of the address-only routines

Scanning `src/` and `include/` for declarations and calls of the form `FUN_00e...` gives 125 distinct addresses inside the
statically linked CRT with call sites: 2,231 calls, of which **72 addresses have a real CRT name bound in
`build/units.json` and 53 do not**. The CRT itself is only `0x00ec30b0`–`0x00ecdfff`; the rest of `0x00e0xxxx` is
Havok, Gamebryo and Bink, so a range-based assumption about "the CRT region" is wrong for this image.

The high-traffic primitives are all proven: `memset` (255 calls), `__RTDynamicCast` (173), `memcpy`/`memmove` (76),
`memcpy_s` (67), `abs` (59), `strstr` (38), `strcpy_s` (37), `atoi` (30), `__CXXThrowException` (29), `strlen` (26),
`rand` (26), `sprintf` (23). The residual risk is concentrated in a few bodies that were named only `FUN_...` while the
real name was bound to a low-address trampoline (`_floor` at `0x00406cc0`, `_sprintf_s` at `0x00406d00`, `_memcpy_s` at
`0x004b7580`):

| Address | Calls | Implied identity | Why it is not proven |
| --- | ---: | --- | --- |
| `0x00ec7c6b` | 108 | `_memmove_s` | no symbol at all in the recipe; five bytes past the bound `memcpy_s` |
| `0x00ec7230` | 59 | `memcpy` | only `?_FUN_00ec7230@@...`; every call is a plain non-overlapping copy |
| `0x00ec9774` | 27 | `fprintf` | the recipe has no `_fprintf` binding anywhere |
| `0x00ec3205` | 13 | `std::ios_base` init helper | only owner-suffixed `FUN_` names |
| `0x00ec6940` | 11 | `floor` | `_floor` is bound only at `0x00406cc0` |
| `0x00ec79a1` | 8 | `std::exception` destructor | invented destructor name in one unit |
| `0x00ecbc80` | 7 | `log` | file comment only |
| `0x00ec85e3` | 7 | `__errno` | shape implies it; no name |
| `0x00ecdb42` | 5 | `strerror` | paired with `__errno` at the call site |
| `0x00ec862c` | 4 | `rename`/`MoveFileA` | comment only |
| `0x00ec9610` | 4 | `asinf` | PDB comment in one file |

### Bindings that contradict each other

Four addresses are bound to names that are not the same function, so a port-time prototype can be order-dependent:

| Address | Conflict | Risk |
| --- | --- | --- |
| `0x00ec44d0` | `_memcpy` **and** `_memmove` (plus five softer aliases) | benign only if the body is really the overlap-safe one; 76 call sites |
| `0x00ec7ce3` | `_memmove_s` **and** `_FNV_strncpy_s_standin` | different semantics for the same four arguments |
| `0x00ec7ec0` | `__strnicmp` (case-insensitive) **and** `strncmp` | flips case sensitivity at 14 call sites |
| `0x00ecdf2d` | `double(int,unsigned)` **and** `double(const char*,char**)` | the only call uses the `strtod` shape |

`0x00ec65a6` (`strcpy_s`) is bound with three different return types at one address; harmless at the call sites but
order-dependent for a prototype. `0x00ec7750` additionally carries a `strcmp`-shaped alias beside `_strstr`.

### What this means for porting

None of these has to be resolved in isolation. The differential drivers compile the reference translation unit, which
already contains the calls at these addresses, and compare outputs; if a port reproduces the reference's results on the
corpus, the alias was resolved correctly for that use. The census decides the **order**: a function whose unit calls
`0x00ec7c6b` (108 sites) or `0x00ec7230` (59) is worth a corpus; one that calls a single `FUN_00ec31xx` STL helper is
not, until something forces it.
## Resolved by execution

Two of the three hot entries in the table above were settled by running the original bytes rather than reading them
(`tests/probe/`):

| Address | Was | Is |
| --- | --- | --- |
| `0x00ec7c6b` | `_memmove_s`, 108 call sites, no symbol anywhere | **not a function.** `0x00ec7c66` is `memcpy_s`, whose prologue is the hotpatch form `8b ff 55 8b ec`; `0x00ec7c6b` is its body five bytes in and reads `[ebp+0x14]`. Called cold it faults; called through `0x00ec7c66` it copies and returns 0. Nothing separate to port. |
| `0x00ec7230` | `memcpy`, 59 call sites | **overlap-safe.** With `dst = src + 4` it produces the buffered result, so it is `memmove` behaviour. Ports may treat it as `memmove`. |

That leaves `0x00ec9774` (27 calls, presumed `fprintf`) as the largest unproven routine. It takes a `FILE*`, so the
probe needs a mapped `FILE` structure or a stub for its error path before it can run.

The lesson generalises: an address that is five bytes past a bound function is usually that function's hotpatch body
or a jump thunk, not a second function. Check the bytes before inventing an identity for it.