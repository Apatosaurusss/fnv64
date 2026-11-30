"""Extract the form-type inventory from the reference tree.

Two facts in the reference are mechanically derivable rather than guessed:

* `src/fallout_shared/tesdatahandler.cpp` maps a record type index to `new Class` in the 104-case factory;
* `src/fallout_shared/tesdatahandler_forms.h` asserts `sizeof(Class)` for every form class it allocates.

Joining them gives type index -> class -> size, which is the table `x64-port/src/form_factory.hpp` carries.

    python extract_form_types.py <reference repo root>

The output is C++ rows ready to paste, and a summary on stderr. The reference tree is supplied by the caller; neither
the repository nor this script contains any game data.
"""

import re
import sys


def factory_cases(path):
    """type index -> class name, from the 104-case factory only (not every switch in the file)."""
    with open(path, encoding="utf-8", errors="replace") as stream:
        text = stream.read()

    start = text.find("TESDataHandler::CreateFormOfType")
    if start < 0:
        raise SystemExit("factory not found in " + path)
    open_brace = text.find("{", start)
    depth = 0
    end = len(text)
    for index in range(open_brace, len(text)):
        if text[index] == "{":
            depth += 1
        elif text[index] == "}":
            depth -= 1
            if depth == 0:
                end = index
                break
    body = text[open_brace:end]

    cases = {}
    current = None
    for line in body.splitlines():
        match = re.search(r"case\s+(\d+)\s*:", line)
        if match:
            current = int(match.group(1))
            continue
        if current is None:
            continue
        alloc = re.search(r"new\s+([A-Za-z_]\w*)\s*[\(\;]", line)
        if alloc:
            cases[current] = alloc.group(1)
            current = None
        elif re.search(r"\bbreak\s*;", line):
            current = None
    return cases


def class_sizes(path):
    """class name -> size, from `typedef char check_<Class>_size[(sizeof(<Class>) == 0x..)`."""
    sizes = {}
    pattern = re.compile(
        r"check_(\w+)_size\s*\[\s*\(\s*sizeof\s*\(\s*(\w+)\s*\)\s*==\s*(0x[0-9a-fA-F]+|[0-9]+)"
    )
    with open(path, encoding="utf-8", errors="replace") as stream:
        for line in stream:
            match = pattern.search(line)
            if match:
                name, _, value = match.groups()
                sizes[name] = int(value, 0)
    return sizes


def signatures(path):
    """type index -> fourcc text, from the comment layout of form_type.hpp is not needed; ENUM_FORM_ID is."""
    return {}


def main(argv):
    if len(argv) != 1:
        raise SystemExit(__doc__)
    root = argv[0].rstrip("\\/")

    cases = factory_cases(root + r"\src\fallout_shared\tesdatahandler.cpp")
    sizes = class_sizes(root + r"\src\fallout_shared\tesdatahandler_forms.h")

    missing_size = sorted(name for name in cases.values() if name not in sizes)
    for type_index in sorted(cases):
        class_name = cases[type_index]
        size = sizes.get(class_name)
        text = ("0x%x" % size) if size is not None else "0"
        print("    {%3d, %-32s %s}," % (type_index, class_name + ",", text))

    print("cases: %d, with size: %d, without: %d" %
          (len(cases), len(cases) - len(missing_size), len(missing_size)), file=sys.stderr)
    if missing_size:
        print("no compile-time size: " + ", ".join(sorted(set(missing_size))), file=sys.stderr)


if __name__ == "__main__":
    main(sys.argv[1:])
