"""Writes the path corpus both drivers read: one "base<TAB>relative" case per line."""

import itertools
import sys
from pathlib import Path

BASES = [
    "C:\\Games\\FNV",
    "C:\\Games\\FNV\\",
    "\\\\server\\share",
    "\\\\server\\share\\",
    "\\root",
    "\\root\\",
    "relative\\dir",
    "C:",
    "C:\\",
    "data",
]

RELATIVES = [
    "file.nif",
    "sub\\file.nif",
    "..\\up\\file",
    "..\\..\\top",
    ".\\here",
    "a\\..\\b",
    "sub\\..\\..\\x",
    "\\abs\\f",
    "/slash/f",
    "a//b",
    "",
    "..\\",
    "x\\..",
    "..",
    ".",
    "a\\..\\..\\..\\z",
]


def main(argv):
    out = Path(argv[1] if len(argv) > 1 else "corpus.txt")
    lines = [base + "\t" + relative for base, relative in itertools.product(BASES, RELATIVES)]
    out.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print("%d cases -> %s" % (len(lines), out))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
