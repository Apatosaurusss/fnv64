"""Disassemble a byte range of the retail executable.

The probe calls original functions; this reads them. It is the other half of the evidence for an address that no
reconstruction covers, where the only remaining question is "which constants does this body push?".

    pip install capstone pefile
    python disasm_range.py "C:\\Program Files\\GOG Galaxy\\Games\\Fallout New Vegas\\FalloutNV.exe" 0x00866770 --bytes 0x400

`--calls 0x00aa3cc0` keeps only the instructions that matter for an extracted argument table: the `push` immediates
before each call to that target are printed as one line, in push order.

The executable is supplied by the caller; the repository contains none.
"""

import argparse
import sys

import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_32


def file_offset(pe, image_base, address):
    rva = address - image_base
    for section in pe.sections:
        start = section.VirtualAddress
        if start <= rva < start + section.Misc_VirtualSize:
            return section.PointerToRawData + (rva - start)
    raise SystemExit("address 0x%x is not inside a section" % address)


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe")
    parser.add_argument("address", type=lambda text: int(text, 0))
    parser.add_argument("--bytes", type=lambda text: int(text, 0), default=0x200)
    parser.add_argument("--calls", type=lambda text: int(text, 0), default=None)
    args = parser.parse_args(argv)

    pe = pefile.PE(args.exe, fast_load=True)
    with open(args.exe, "rb") as stream:
        stream.seek(file_offset(pe, pe.OPTIONAL_HEADER.ImageBase, args.address))
        chunk = stream.read(args.bytes)

    instructions = Cs(CS_ARCH_X86, CS_MODE_32)
    pushes = []
    found = 0
    for instruction in instructions.disasm(chunk, args.address):
        if args.calls is None:
            print("%08x  %-28s %s %s" % (instruction.address, instruction.bytes.hex(),
                                         instruction.mnemonic, instruction.op_str))
        else:
            if instruction.mnemonic == "push":
                operand = instruction.op_str
                try:
                    pushes.append(int(operand, 0))
                except ValueError:
                    pushes.append(operand)
            elif instruction.mnemonic == "call" and int(instruction.op_str, 0) == args.calls:
                # Right-to-left argument order: the first push is the last parameter.
                print("call %08x  args=%s" % (instruction.address, pushes))
                pushes = []
                found += 1
            elif instruction.mnemonic in ("jmp", "ret"):
                pushes = []
        if instruction.mnemonic == "ret":
            break

    if args.calls is not None:
        print("%d call(s) to 0x%x" % (found, args.calls))


if __name__ == "__main__":
    main(sys.argv[1:])
