# Allocator and synchronisation substrate

Scope from `build/units.json` (retail addresses and byte-match sizes). The five named allocator units plus
`zerooverheadheap.cpp` and `bsreadwritelock.cpp` are **101 functions / 15,358 bytes**; the allocator core alone is
**87 functions / 13,645 bytes**. There is **no inline assembly** in any of them: they use Win32 `Interlocked*` imports,
`EnterCriticalSection`, and compiler TLS.

## Units

| Unit | Functions | Bytes | Address range |
| --- | ---: | ---: | --- |
| `src/bscore/abstractheap.cpp` | 19 | 5,786 | `0x00aa8f50`–`0x00aaa660` |
| `src/bscore/memorymanager.cpp` | 21 (15 allocator) | 2,371 (2,040) | `0x00aa39c0`–`0x00aa46a0` |
| `src/bscore/memorypool.cpp` | 13 | 2,079 | `0x00aa66a0`–`0x00aa7260` |
| `src/bscore/scrapheap.cpp` | 24 | 2,869 | `0x00aa53f0`–`0x00aa5f30` |
| `src/bscore/memoryheap.cpp` | 17 | 1,008 | `0x00aa79a0`–`0x00aa7e20` |
| `src/bscore/zerooverheadheap.cpp` | 5 | 500 | `0x00aa7530`–`0x00aa7700` |
| `src/bscore/bsreadwritelock.cpp` | 7 (6 lock) | 745 (680) | `0x00aa6060`–`0x00aa62e0` |

## The allocation chain

`MemoryManager::Allocate` (`0x00aa3e40`, the engine's `FormHeap_Allocate`) rounds the size (`≤8 → 8`, else
`(n+3) & ~3`) and then tries, in order:

1. a fixed-size **`MemoryPool`** when `size <= 0x3fc`, through `DAT_011f67b8[size >> 2]`;
2. the **per-thread heap**, `pHeapsByContextA[tlsHeapIndex]` (TLS int at `0x012722b4`);
3. the **main heap**, `pHeapsByContextA[65]`;
4. `DoSystemAllocation` (`malloc`), but only after `ProcessMemoryProblem` approves it.

Layouts configured by `MemoryManager::SpecifyMemoryLayout` (`0x00866e00`): main heap `AbstractHeap` reserve
`0x0c800000` / commit `0x05500000`; a 1,589,248-byte `ZeroOverheadHeap` for contexts 0/3/9; a second `AbstractHeap`
reserve `0x04000000` / commit `0x00200000` for context 23. `SpecifyPools` (`0x00866770`) creates **37 fixed pools**
(8 … 596 bytes, page counts `poolSize >> 12`).

`MemoryManager::GetGeneralAllocator` (`0x00aa42e0`) is the thread scrap heap: one `ScrapHeapBuffer` per
`GetCurrentThreadId()` in `kThreadScrapHeapMap`, backed by `ScrapHeapManager` (`DAT_011f63b4`), which caches up to 64
buffers of 8 MB reservation each.

## Global state

| Symbol | Address | Kind | Role |
| --- | --- | --- | --- |
| `g_memoryManager` | `0x011f6238` | object, 0x134 | singleton |
| ├ `ppHeaps` | `0x011f6240` | `IMemoryHeap**` | 3 entries |
| ├ `pHeapsByContextA[66]` | `0x011f6244` | array | context → heap |
| ├ `kThreadScrapHeapMap` | `0x011f634c` | map | thread ID → scrap buffer |
| ├ `bAllowPoolUse` | `0x011f6361` | bool | gate for the pool path |
| └ `iMallocBytes`, `iSysAllocBytes` | `0x011f6368`, `0x011f6364` | uint | counters |
| `ms_pPoolAddressMap` | `0x011f63b8` | `MemoryPool*[256]` | `ptr >> 24` → pool |
| `DAT_011f67b8` | `0x011f67b8` | `MemoryPool*[256]` | `size >> 2` → pool |
| `DAT_011f63b4` | `0x011f63b4` | pointer | `ScrapHeapManager` |
| `g_spinLock` | `0x011f4480` | object 0x20 | process-wide recursive spin lock |
| TLS block | `0x01272000`–`0x012722b8` | 0x2b8 | all engine static TLS; heap context at `0x012722b4` |

## Locking

`BSReadWriteLock` packs a writer bit (`0x80000000`), a reader count in the low 28 bits, and a writer thread ID:

| Function | Address | Bytes |
| --- | ---: | ---: |
| `LockForWrite` | `0x00aa6060` | 184 |
| `LockForRead` | `0x00aa5ff0` | 111 |
| `TryLockForRead` | `0x00aa6120` | 143 |
| `TryLockForWrite` | `0x00aa61b0` | 103 |
| `TryLockForWriteAndReserve` | `0x00aa6220` | 158 |
| `UnlockRead` | `0x00aa62c0` | 21 |
| `UnlockWrite` | `0x00aa62e0` | 71 |

`BSSpinLock::Lock` (`0x0040fbf0`) is a re-entrant owner-ID spin with `Sleep(0)`, switching to `Sleep(1)` after 10,000
attempts. `RecursiveSpinLock` is never out of line — it is inlined into every caller (canonical body at
`src/staging/blk_00c40000_od_ob1_variant.cpp:15446`) and is 0x20 bytes, 32-byte aligned. `AbstractHeap` embeds an x86
`CRITICAL_SECTION` at offset `0x20d8`, which is 24 bytes on x86 and cannot be carried to x64.

## What an x64 replacement must preserve

- **Thread affinity**: per-thread heap selection through a TLS context int; one scrap buffer per thread ID, freed
  during `~MemoryManager`; lock recursion by thread ID.
- **Sizes**: main heap 200 MB reserve / 85 MB commit; second heap 64 MB / 2 MB; bump heap 1,589,248 B; scrap 8 MB per
  buffer with a 64 KB initial commit and a 64-buffer cache; pools 8–596 bytes with page counts `poolSize >> 12`.
- **Region invariant**: pool lookup is `ptr >> 24` over 256 slots at `i << 24`, which `MemoryManager::Size` and
  `MemoryPool::RegisterInPools` depend on. A 64-bit heap cannot keep that mapping without changing both.
- **Alignment**: default 4, request ≤8 becomes 8, otherwise `(n+3) & ~3`; 8-byte block header; free-list nodes overlay
  pool blocks; scrap keeps its own 8-byte header with a freed bit `0x80000000`.
- **Failure behaviour**: `BaseAllocate` returns null on commit failure rather than throwing; `MemoryManager::Allocate`
  loops through `ProcessMemoryProblem` (`0x00866a90`) — purge caches, free scrap, collect, clear cells, free pool pages,
  pause IO — before allowing `malloc`; `ZeroOverheadHeap::Deallocate` is a no-op; `MemoryManager` **exits the process**
  if the page file is under 512 MB.

## Already covered on x64

`x64-port/src/virtual_pages.*` gives `VirtualPages` (page reserve/commit/decommit, bounds and page-multiple checks,
offsets above 4 GiB) and `PageScratch` (bump allocation, power-of-two alignment from the real cursor address,
geometric commit growth, LIFO rewind, half-tail decommit with a 64 KB floor), plus `thread_scrap_heap()`. That is the
`ScrapHeapBuffer` subset, already exercised by `--check-virtual-pages` and the unit suite.

Not covered: the 64-buffer cache, `ScrapHeap::Size`, `AbstractHeap` (block headers, free lists, coalescing, bucket
stats), `MemoryPool`, `MemoryManager` dispatch and `ProcessMemoryProblem`, TLS heap contexts, `ZeroOverheadHeap`, and
both lock types.
