# Running the original bytes

`probe.py` maps the retail executable into a 32-bit Unicorn instance and calls one function with a cdecl frame, then
reports `eax`, `eip` and any memory window you ask for. It exists for the addresses `build/units.json` names only by
number, where argument shapes and neighbouring bytes are otherwise the only evidence.

```powershell
pip install unicorn pefile
python probe.py "C:\Program Files\GOG Galaxy\Games\Fallout New Vegas\FalloutNV.exe" 0x00ec7230 `
    --write 0x00302000:000102030405060708090a0b0c0d0e0f `
    --args 0x00301000,0x00302000,16 --read 0x00301000:16
```

The executable is supplied by the caller; the repository contains none, and nothing here modifies the game.

## What it settled on the first run

| Address | Guess from the census | What execution showed |
| --- | --- | --- |
| `0x00ec7c6b` | `_memmove_s`, 108 call sites, "no symbol at all" | **not a function.** `0x00ec7c66` is `memcpy_s` (`8b ff 55 8b ec` â€” the `mov edi,edi; push ebp; mov ebp,esp` hotpatch prologue) and `0x00ec7c6b` is its body, five bytes in, reading `[ebp+0x14]`. Called cold it faults; called through `0x00ec7c66` it copies and returns 0. There is nothing separate to port. |
| `0x00ec7230` | `memcpy`, 59 call sites | **overlap-safe.** With `dst = src + 4` it produces the buffered result, so it is `memmove` behaviour (or a `memcpy` that forwards to it). A port may treat it as `memmove`. |

Calling `0x00ec7c66` with a destination smaller than the count faults inside the error path: it reaches the invalid
parameter handler, which needs stubbing. The success path is enough to identify the function.

## Limits

- 32-bit only, one function at a time. A function that calls engine code needs those callees mapped and their state
  set up; leaf routines (copies, string and math helpers) work directly.
- Error paths frequently call `_invalid_parameter` or raise; expect a fault and treat the success path as the result.
- This executes the original machine code, so it belongs to the same research category as reading the bytes for
  comparison. It is not a way to run the game.

## Hashes, checked against the function itself

`bsa_hash.cpp` implements the archive name hash. Its algorithm is public BSA format documentation, so the interesting
question is not whether it matches a description but whether it matches **this** executable. `hash_corpus.py` calls the
original `ComputeNameHash` (`0x00afd4e0`) once per line, and the port prints the same values:

```powershell
python x64-port\tests\probe\hash_corpus.py "C:\Program Files\GOG Galaxy\Games\Fallout New Vegas\FalloutNV.exe" corpus.txt > original.txt
fnv64_hash_driver.exe corpus.txt > port.txt
fc port.txt original.txt
```

Corpus: the file and folder names of `Fallout - Misc.bsa` and `Update.bsa` — 254 entries, 32 of them folders — taken
from `fnv64_x64 --list-bsa`. Result: **0 differences**.

Two facts that the description alone got wrong here, both found by this comparison before the tests were written:

- the high dword **adds** the two rolling hashes rather than chaining them, and the stem slice stops three characters
  before the end, not two;
- a file record hashes its **name**, not the folder path, so `menus\tutorial_menu.xml` hashes as `tutorial_menu` plus
  `.xml`.

## Reading a body instead of calling it

Not every question needs execution. `MemoryManager::SpecifyPools` (`0x00866770`) is 37 straight-line calls whose
arguments are constants, so disassembly answers it exactly where a probe would have to build the whole memory manager
first:

```powershell
python x64-port\tests\probe\disasm_range.py "C:\Program Files\GOG Galaxy\Games\Fallout New Vegas\FalloutNV.exe" 0x00866770 --bytes 0x700 --calls 0x00aa3cc0
```

That prints one line per call with the pushed arguments in push order, which yielded the 37 pool block sizes now in
`x64-port/src/fixed_pool.hpp`. Use it for any address whose body is data or arithmetic rather than behaviour.