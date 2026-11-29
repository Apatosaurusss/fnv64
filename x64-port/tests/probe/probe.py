"""Run one function of the retail executable in Unicorn and report what it did.

Some addresses in `build/units.json` carry no name and no source, so argument shapes and neighbours are all the
evidence there is. This runs the original bytes instead: map the PE where the loader would, set up a cdecl frame,
execute, and read back registers and memory. No source is needed for the function under test.

    python probe.py FalloutNV.exe 0x00ec7230 --args 0x00301000,0x00302000,16 --read 0x00301000:16

Requires `pip install unicorn pefile`. It reads the executable the caller supplies; the repository contains none.

Caveat that matters: the emulator is x86-32, so a function that calls other engine code needs those callees mapped
and set up. Leaf routines (CRT copies, math, string helpers) work directly. Error paths often call the invalid
parameter handler and will fault unless that handler is stubbed.
"""

import argparse
import struct
import sys

import pefile
from unicorn import UC_ARCH_X86, UC_MODE_32, Uc
from unicorn.x86_const import (
    UC_X86_REG_EAX,
    UC_X86_REG_EBP,
    UC_X86_REG_EBX,
    UC_X86_REG_ECX,
    UC_X86_REG_EDI,
    UC_X86_REG_EDX,
    UC_X86_REG_EIP,
    UC_X86_REG_ESI,
    UC_X86_REG_ESP,
)

STACK_BASE = 0x00200000
STACK_SIZE = 0x00100000
SCRATCH_BASE = 0x00300000
SCRATCH_SIZE = 0x00100000
SENTINEL = 0x00100000
SENTINEL_SIZE = 0x1000


class Image:
    def __init__(self, path):
        self.pe = pefile.PE(path, fast_load=True)
        self.base = self.pe.OPTIONAL_HEADER.ImageBase
        self.uc = Uc(UC_ARCH_X86, UC_MODE_32)
        self.uc.mem_map(STACK_BASE, STACK_SIZE)
        self.uc.mem_map(SCRATCH_BASE, SCRATCH_SIZE)
        self.uc.mem_map(SENTINEL, SENTINEL_SIZE)
        for section in self.pe.sections:
            va = self.base + section.VirtualAddress
            data = section.get_data()
            size = max(section.Misc_VirtualSize, len(data))
            size = (size + 0xFFF) & ~0xFFF
            if size == 0:
                continue
            self.uc.mem_map(va, size)
            if data:
                self.uc.mem_write(va, data)

    def call(self, address, args, count=1_000_000):
        """cdecl call with integer arguments; returns EAX."""
        uc = self.uc
        for reg in (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
                    UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP):
            uc.reg_write(reg, 0)
        esp = STACK_BASE + STACK_SIZE - 0x100
        for value in reversed(args):
            esp -= 4
            uc.mem_write(esp, struct.pack("<I", value & 0xFFFFFFFF))
        esp -= 4
        uc.mem_write(esp, struct.pack("<I", SENTINEL))
        uc.reg_write(UC_X86_REG_ESP, esp)
        uc.reg_write(UC_X86_REG_EIP, address)
        uc.emu_start(address, SENTINEL, count=count)
        return uc.reg_read(UC_X86_REG_EAX)

    def eip(self):
        return self.uc.reg_read(UC_X86_REG_EIP)

    def read(self, address, size):
        return bytes(self.uc.mem_read(address, size))

    def write(self, address, data):
        self.uc.mem_write(address, data)


def parse_args(values):
    return [int(value, 0) for value in values.split(",") if value]


def main(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument("exe")
    parser.add_argument("address", type=lambda s: int(s, 0))
    parser.add_argument("--args", default="", help="comma-separated integer arguments, left to right")
    parser.add_argument("--write", default="", help="ADDRESS:HEXBYTES placed in memory before the call")
    parser.add_argument("--read", default="", help="ADDRESS:SIZE dumped after the call")
    options = parser.parse_args(argv[1:])

    image = Image(options.exe)
    if options.write:
        where, _, hexbytes = options.write.partition(":")
        image.write(int(where, 0), bytes.fromhex(hexbytes))

    arguments = parse_args(options.args)
    eax = image.call(options.address, arguments)
    print("address 0x%08x  args %s" % (options.address, arguments))
    print("eax     0x%08x" % eax)
    print("eip     0x%08x" % image.eip())

    if options.read:
        where, _, size = options.read.partition(":")
        data = image.read(int(where, 0), int(size, 0))
        print("memory  %s" % data.hex(" "))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
