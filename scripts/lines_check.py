#!/usr/bin/env python3
"""Enforces the 500-line ceiling of `docs/CODING_CONVENTIONS.md`, Testing: one file, one responsibility.

Every C++ file under `app/` and `lib/` — source, header, template/inline unit or module unit, whatever its
extension — stays at or below 500 physical lines, blank lines and comments included. Headers carry the same ceiling
as sources on purpose: a rule that stopped at `.cpp` would be dodged by moving the logic into a header instead. A
file over the ceiling is split along its responsibility, never compressed to fit. Run from the repository root:
    python3 scripts/lines_check.py    # make lines-check: one line per file over the ceiling, exit 1
"""
from __future__ import annotations

import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
SOURCE_DIRS = ("app", "lib")
MAX_LINES = 500
# Every extension a C++ source, header, template/inline unit or module unit is written with. Matched
# case-sensitively: `.C` and `.H` are their own entries, and `.c` (C, which this repository does not compile) is not
# one of them.
SOURCE_SUFFIXES = {
    ".cpp", ".cc", ".cxx", ".c++", ".cp", ".C",
    ".hpp", ".hh", ".hxx", ".h++", ".hp", ".h", ".H",
    ".inl", ".ipp", ".tpp", ".txx",
    ".ixx", ".cppm", ".ccm", ".cxxm", ".c++m", ".mpp",
}


def line_count(path: pathlib.Path) -> int:
    """Physical lines: one per newline, plus a last one the file does not terminate — blanks and comments counted."""
    data = path.read_bytes()
    return data.count(b"\n") + (1 if data and not data.endswith(b"\n") else 0)


def sources(root: pathlib.Path) -> list[pathlib.Path]:
    """Every C++ file under app/ and lib/, sorted — the tree the ceiling applies to."""
    found = [path for directory in SOURCE_DIRS for path in (root / directory).rglob("*")]
    return sorted(path for path in found if path.is_file() and path.suffix in SOURCE_SUFFIXES)


def main(root: pathlib.Path = ROOT) -> int:
    counts = [(path, line_count(path)) for path in sources(root)]
    over = [(path, lines) for path, lines in counts if lines > MAX_LINES]
    if over:
        for path, lines in over:
            print(
                f"{path.relative_to(root).as_posix()}: {lines} lines — over the {MAX_LINES}-line ceiling; "
                "split it along its responsibility, never compress it to fit",
                file=sys.stderr,
            )
        return 1
    print(f"lines-check: {len(counts)} files, every one at or below {MAX_LINES} lines")
    return 0


if __name__ == "__main__":
    sys.exit(main())
