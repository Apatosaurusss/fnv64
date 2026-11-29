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
| `0x00ec7c6b` | `_memmove_s`, 108 call sites, "no symbol at all" | **not a function.** `0x00ec7c66` is `memcpy_s` (`8b ff 55 8b ec` — the `mov edi,edi; push ebp; mov ebp,esp` hotpatch prologue) and `0x00ec7c6b` is its body, five bytes in, reading `[ebp+0x14]`. Called cold it faults; called through `0x00ec7c66` it copies and returns 0. There is nothing separate to port. |
| `0x00ec7230` | `memcpy`, 59 call sites | **overlap-safe.** With `dst = src + 4` it produces the buffered result, so it is `memmove` behaviour (or a `memcpy` that forwards to it). A port may treat it as `memmove`. |

Calling `0x00ec7c66` with a destination smaller than the count faults inside the error path: it reaches the invalid
parameter handler, which needs stubbing. The success path is enough to identify the function.

## Limits

- 32-bit only, one function at a time. A function that calls engine code needs those callees mapped and their state
  set up; leaf routines (copies, string and math helpers) work directly.
- Error paths frequently call `_invalid_parameter` or raise; expect a fault and treat the success path as the result.
- This executes the original machine code, so it belongs to the same research category as reading the bytes for
  comparison. It is not a way to run the game.
