# Platform interfaces the port has to provide

Inventory taken from the retail executable's import table (17 DLLs, 280 imports, no delay-loads) and from the
reconstructed wrappers in `src/`. This is the checklist for step 4 of the port plan: every group below must be
answered by an x64 implementation, a stub, or an explicit "not supported yet".

## Imports, by DLL

| DLL | Imports | What it is for |
| --- | ---: | --- |
| `kernel32.dll` | 138 | files and IO, threads and sync, TLS, heap, ticks and QPC, code pages. Roughly 35 are static-CRT internals, not engine calls |
| `user32.dll` | 37 | window, class, message loop, cursors, hooks, raw key state, display enumeration |
| `d3dx9_38.dll` | 25 | shader assemble and compile, texture and surface load/save, D3DX math |
| `wsock32.dll` | 21 | Winsock 1.1 (Havok socket layer, loopback) |
| `galaxywrp.dll` | 11 | GOG Galaxy/Steam shim |
| `binkw32.dll` | 9 | Bink video |
| `winmm.dll` | 8 | `timeGetTime`, seven `mmio*` for RIFF/WAV |
| `ole32.dll` | 7 | COM init, `CoCreateInstance`, task allocator |
| `advapi32.dll` | 6 | registry, `GetUserNameA` |
| `libvorbisfile.dll` | 6 | Ogg Vorbis decode |
| `comctl32.dll` | 3 | `InitCommonControlsEx`, image lists |
| `shell32.dll` | 3 | `CommandLineToArgvW`, `SHGetFolderPathA`, `ShellExecuteA` |
| `xinput1_3.dll` | 2 | `XInputGetState`, `XInputSetState` |
| `d3d9.dll` | 1 | only `D3DPERF_SetOptions`; `Direct3DCreate9`/`Ex` are resolved at run time through `LoadLibraryA` + `GetProcAddress` |
| `gdi32.dll` | 1 | `GetStockObject` |
| `dinput8.dll` | 1 | `DirectInput8Create` |
| `dsound.dll` | 1 | ordinal 11, `DirectSoundCreate8` |

Absent, and therefore not a porting problem: `oleaut32`, `version`, `psapi`, `dbghelp`; no `CreateFileMapping` or
`MapViewOfFile` (file IO is `CreateFileA` + `ReadFile` + `SetFilePointerEx`, or CRT `fopen`).

Two facts that shape the work:

- **the synchronisation surface is enormous.** 285 units reference `InterlockedDecrement`, 243 `InterlockedIncrement`, 161
  `TlsGetValue`, 54 `LeaveCriticalSection`, 53 `EnterCriticalSection`. Threading is not a corner of the engine.
- **Direct3D is late-bound.** Only `D3DPERF_SetOptions` is imported; the device comes from `Direct3DCreate9Ex`/`9` looked
  up at run time (`src/staging/blk_00e60000_o2.cpp:319-330`), so an x64 port may substitute its own device creation
  without touching the import table.

## Engine-owned wrapper units

`src/bssystem/*` plus `src/gamebryo2.2/corelibs/nisystem/*` is 48 units, 316 functions, 57,509 bytes. The largest:

| Bytes | Functions | Unit |
| ---: | ---: | --- |
| 38,271 | 114 | `src/bssystem/archive.cpp` |
| 2,522 | 12 | `src/bssystem/filefinder.cpp` |
| 2,221 | 21 | `src/bssystem/bsfile.cpp` |
| 1,568 | 13 | `src/bssystem/console/bsconsolefilecache.cpp` |
| 1,252 | 6 | `src/bssystem/console/bsfile_console.cpp` |
| 1,206 | 12 | `src/gamebryo2.2/corelibs/nisystem/nistandardallocator.cpp` |
| 883 | 8 | `src/gamebryo2.2/corelibs/nisystem/nimemorydefines.cpp` |
| 850 | 15 | `src/bssystem/bsfilecache.cpp` |
| 781 | 9 | `src/gamebryo2.2/corelibs/nisystem/console/nifile_console.cpp` |
| 599 | 9 | `src/gamebryo2.2/corelibs/nisystem/nifile_iso_variant.cpp` |

Adjacent, and just as central: `src/bscore/abstractheap.cpp` (5,786 bytes), `bssimplelist.cpp` (3,850),
`scrapheap.cpp` (2,869), `memorymanager.cpp` (2,371), `memorypool.cpp` (2,079), `memoryheap.cpp` (1,008).

## What an existing port groups them into

`SgtMetz/fnv-web-recomp` (MIT) is the closest published mapping of imports to a platform layer. Its `port/recomp/`
files and what they stand in for, names only:

| Their file | Groups |
| --- | --- |
| `pal_kernel.cpp` | kernel32: threads, mutexes, events, TLS, file open/read/seek, time, memory status, INI |
| `pal_user.cpp` | user32, gdi32, comctl32, shell32, ole32, winmm `mmio`, Winsock, Bink, XInput, Steam |
| `pal_input.cpp` | dinput8 |
| `pal_dsound.cpp` | dsound |
| `pal_dshow.cpp` | DirectShow, on ole32 |
| `pal_d3d9.cpp` | d3d9 |
| `pal_d3dx.cpp` | d3dx9_38 |
| `pal_fs*.cpp` | the file layer behind `archive.cpp`, `bsfile*`, `nifile*`, `nipath.cpp` |
| `fnv_intrinsics.cpp` | the `Interlocked*`/TLS intrinsics |

Their grouping is a useful cross-check, not a design this project has to follow: it exists to serve a WebAssembly host,
and it folds several DLLs into single files. The gaps worth naming here: `libvorbisfile` has no dedicated file (handled
inside `pal_user.cpp`), `galaxywrp` is folded in, and `advapi32` registry access is inside `pal_kernel.cpp`.

## Consequence for the port

The first four groups to answer, in the order the diagnostics will need them: file IO (already partly answered by the
BSA readers), the heap and allocator (`abstractheap`, `memorymanager`, `scrapheap`), time (`QueryPerformanceCounter`,
`GetTickCount`), and threads/sync (the `Interlocked*` surface above). Graphics and audio come later and can be replaced
wholesale, because the engine reaches them through its own wrapper units.
