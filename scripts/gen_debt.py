#!/usr/bin/env python3
"""Generates docs/DEBT.md from the `ponytail:` markers under app/ and lib/, and checks the page against them.

A marker is a deliberate shortcut with a known ceiling: the comment names what the short version cannot do and how
the full one would be written, so the deferral is readable where the code is (`docs/CODING_CONVENTIONS.md`,
Comments, is the rule). This script collects them into one table, so the debt is listed, counted, and noticed when
it is paid. Run from the repository root:
    python3 scripts/gen_debt.py            # rewrites docs/DEBT.md, fails on a marker out of format
    python3 scripts/gen_debt.py --check    # make debt-check: never writes; fails on a marker out of format or when
                                           # the page on disk is not what the markers generate (a row missing, a row
                                           # for a marker that is gone, a marker text changed, a line moved)
"""
from __future__ import annotations

import argparse
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT = pathlib.Path("docs") / "DEBT.md"
SOURCE_DIRS = ("app", "lib")
SOURCE_SUFFIXES = {".c", ".cpp", ".cxx", ".h", ".hpp", ".hxx"}
# The one-line form the ledger is read from; anything else that says "ponytail:" is reported, not guessed at.
MARKER_RE = re.compile(r"^\s*/\* ponytail: (?P<ceiling>.+?) — (?P<upgrade>.+?) \*/?\s*$")
MARKER_CELL_RE = re.compile(r"^\| `[^`]+` \| `(?P<path>[^`]+):(?P<line>\d+)` \|")
HEADER = """# Debt

A `ponytail:` marker is a deliberate shortcut with a known ceiling — not a TODO and not a bug: the code works today
and the better version is written down instead of half-built. `scripts/gen_debt.py` generates the table below from
every marker under `app/` and `lib/`, and `make debt-check` fails the gate when the two disagree. Paying a debt means
deleting the marker and regenerating this page in the same commit, so the row goes with it."""


def sources(root: pathlib.Path) -> list[pathlib.Path]:
    """Every C/C++ file under app/ and lib/, sorted — the tree the markers can live in."""
    found = [path for directory in SOURCE_DIRS for path in (root / directory).rglob("*")]
    return sorted(path for path in found if path.is_file() and path.suffix in SOURCE_SUFFIXES)


def markers(root: pathlib.Path) -> tuple[list[tuple[str, int, str, str]], list[str]]:
    """(path, line, ceiling, upgrade path) for every marker, plus a finding per marker shaped like neither."""
    found: list[tuple[str, int, str, str]] = []
    findings: list[str] = []
    for path in sources(root):
        name = path.relative_to(root).as_posix()
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            if "ponytail:" not in line:
                continue
            match = MARKER_RE.match(line)
            if match is None or not line.rstrip().endswith("*/"):
                findings.append(
                    f"{name}:{number}: a marker is one line, `/* ponytail: <ceiling> — <upgrade path> */`, one "
                    "sentence each side and within 120 columns"
                )
                continue
            found.append((name, number, match["ceiling"].strip(), match["upgrade"].strip()))
    found.sort()
    return found, findings


def render(found: list[tuple[str, int, str, str]]) -> str:
    """The whole page: the paragraph, the count, then one row per marker, sorted by path."""
    rows = ["| Marker | File:line | Ceiling | Upgrade path |", "|---|---|---|---|"]
    for name, number, ceiling, upgrade in found:
        cell = [text.replace("|", r"\|") for text in (ceiling, upgrade)]
        rows.append(f"| `{name.rsplit('/', 1)[-1]}` | `{name}:{number}` | {cell[0]} | {cell[1]} |")
    table = "\n".join(rows)
    return f"{HEADER}\n\n{len(found)} markers\n\n{table}\n"


def row_key(row: str) -> tuple[str, int]:
    """(path, line) of a table row, the identity two renders of the same marker share."""
    match = MARKER_CELL_RE.match(row)
    return (match["path"], int(match["line"])) if match else (row, 0)


def check(root: pathlib.Path) -> list[str]:
    """Every finding, as 'what is wrong', for a page on disk that is not what the markers generate."""
    found, findings = markers(root)
    expected = render(found)
    page = root / OUT
    disk = page.read_text(encoding="utf-8") if page.exists() else ""
    if disk == expected:
        return findings
    want = {row_key(row): row for row in expected.splitlines() if row.startswith("| `")}
    have = {row_key(row): row for row in disk.splitlines() if row.startswith("| `")}
    for key in sorted(want):
        if key not in have:
            findings.append(f"{OUT.as_posix()}: row for {key[0]}:{key[1]} is missing")
        elif want[key] != have[key]:
            findings.append(f"{OUT.as_posix()}: row for {key[0]}:{key[1]} is stale")
    for key in sorted(have):
        if key not in want:
            findings.append(f"{OUT.as_posix()}: row for {key[0]}:{key[1]}, and there is no such marker")
    if not findings:
        findings.append(f"{OUT.as_posix()}: not what the markers generate — run 'python3 scripts/gen_debt.py'")
    return findings


def main(root: pathlib.Path, check_only: bool) -> int:
    """Write the page, or with check_only only compare it; both modes fail on a marker out of format."""
    if not check_only:
        found, findings = markers(root)
        if findings:
            for finding in findings:
                print(finding, file=sys.stderr)
            return 1
        (root / OUT).parent.mkdir(parents=True, exist_ok=True)
        (root / OUT).write_text(render(found), encoding="utf-8")
        print(f"wrote {OUT.as_posix()} ({len(found)} markers)")
        return 0
    findings = check(root)
    if findings:
        for finding in findings:
            print(finding, file=sys.stderr)
        return 1
    print(f"{OUT.as_posix()} is current ({len(markers(root)[0])} markers)")
    return 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true", help="check only, write nothing — the gate's mode, and the only one")
    sys.exit(main(ROOT, parser.parse_args().check))
