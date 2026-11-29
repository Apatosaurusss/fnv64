"""Ask the original ComputeNameHash (0x00afd4e0) for hashes, so the port can be compared with it.

Each corpus line is "stem<TAB>extension"; one hash is printed per line. The extension includes its dot, or is empty
for a folder record, which is how the archive calls the function.

    python hash_corpus.py "C:\...\FalloutNV.exe" corpus.txt > original.txt
    fnv64_hash_driver.exe corpus.txt > port.txt      (see tests/probe/README.md)
"""

import argparse
import struct
import sys

from probe import SCRATCH_BASE, Image  # noqa: E402  (same folder)

ADDRESS = 0x00AFD4E0


def main(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument("exe")
    parser.add_argument("corpus")
    options = parser.parse_args(argv[1:])

    image = Image(options.exe)
    out_address = SCRATCH_BASE + 0x100
    with open(options.corpus, "r", encoding="utf-8") as handle:
        for slot, line in enumerate(handle):
            line = line.rstrip("\r\n")
            if "\t" not in line:
                continue
            stem, extension = line.split("\t", 1)
            name_address = SCRATCH_BASE + 0x1000 + (slot % 64) * 0x200
            extension_address = SCRATCH_BASE + 0x9000 + (slot % 64) * 0x40
            image.write(name_address, stem.encode("latin-1", "replace") + b"\0")
            image.write(extension_address, extension.encode("latin-1", "replace") + b"\0")
            image.write(out_address, b"\0" * 8)
            image.call(ADDRESS, [name_address, extension_address, out_address])
            print("%016x" % struct.unpack("<Q", image.read(out_address, 8))[0])
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
