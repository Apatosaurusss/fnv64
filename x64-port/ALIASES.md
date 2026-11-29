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
