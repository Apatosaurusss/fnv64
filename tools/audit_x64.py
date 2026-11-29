#!/usr/bin/env python3
"""Read-only source scanner for x64 porting leads; it never edits source files."""

from __future__ import annotations

import argparse
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE_DIRS = ("src", "include", "x64-port/src")
EXTENSIONS = {".c", ".cc", ".cpp", ".h", ".hh", ".hpp", ".inl"}

PATTERNS = {
    "narrowing_casts": re.compile(
        r"\breinterpret_cast\s*<\s*(?:u?int32_t|DWORD|LONG|unsigned\s+int|int|long|"
        r"unsigned\s+long|unsigned\s+long\s+int)\s*>"
    ),
    "x86_calling_conventions": re.compile(r"\b__(?:thiscall|stdcall|fastcall|cdecl|vectorcall)\b"),
    "decompiler_parameters": re.compile(r"\bparam_\d+\b"),
    "decompiler_locals": re.compile(r"\b(?:local_[0-9A-Fa-f]+|[iu]Var\d+|bVar\d+|fVar\d+)\b"),
    "four_byte_padding": re.compile(
        r"\b(?:char|unsigned\s+char|BYTE|uint8_t)\s+\w*(?:pad|padding|gap)\w*\s*\[\s*4\s*\]"
    ),
}


def source_files() -> list[Path]:
    files = []
    for directory in SOURCE_DIRS:
        root = ROOT / directory
        if root.exists():
            files.extend(path for path in root.rglob("*") if path.is_file() and path.suffix.lower() in EXTENSIONS)
    return sorted(files)


def scan() -> dict[str, list[dict[str, object]]]:
    findings = {name: [] for name in PATTERNS}
    for path in source_files():
        try:
            lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
        except OSError:
            continue
        for number, line in enumerate(lines, 1):
            for category, pattern in PATTERNS.items():
                for match in pattern.finditer(line):
                    findings[category].append(
                        {"file": path.relative_to(ROOT).as_posix(), "line": number,
                         "column": match.start() + 1, "match": match.group(0), "text": line.strip()}
                    )
    return findings


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", action="store_true", help="emit all findings and counts as JSON")
    args = parser.parse_args()
    findings = scan()
    counts = {name: len(items) for name, items in findings.items()}
    if args.json:
        print(json.dumps({"root": str(ROOT), "counts": counts, "findings": findings}, indent=2))
        return
    for name, count in counts.items():
        print(f"{name}: {count}")
        for item in findings[name][:12]:
            print(f"  {item['file']}:{item['line']}: {item['text']}")
        if count > 12:
            print(f"  ... {count - 12} additional matches; use --json for the full inventory")


if __name__ == "__main__":
    main()
