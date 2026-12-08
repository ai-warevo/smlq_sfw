#!/usr/bin/env python3
"""Checks the documentation index: every `docs/*.md` page linked from `README.md`, every `local-*`/`prod-*`/`ci-*`
Makefile target named in a docs page, and every relative Markdown link (file and `#anchor`) in `README.md`,
`AGENTS.md`, `docs/*.md` and `todo/*.md` resolving. Run from the repository root:
    python3 scripts/docs_check.py            # make docs-check: one line per finding, exit 1
    python3 scripts/docs_check.py --check    # the same; the script never writes

The facts checked here are the mechanical ones — a prose claim that has gone stale is task 018's. Code spans and
fences are blanked before links are read: the backlog tasks under `todo/` quote the links a future change writes,
and Doxyfile excludes that backlog for the same reason. Anchors follow GitHub's ids, the rule `MARKDOWN_ID_STYLE =
GITHUB` gives Doxygen, so `make docs` resolves the same links this script checks.
"""
from __future__ import annotations

import argparse
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
LINK_FILES = ("README.md", "AGENTS.md")
TARGET_RE = re.compile(r"^(local|prod|ci)-[a-z0-9-]+$")
RULE_RE = re.compile(r"^([a-z0-9-]+)\s*:", re.MULTILINE)
LINK_RE = re.compile(r"\[[^\]]*\]\(([^)]*)\)")
HEADING_RE = re.compile(r"^#{1,6}\s+(.*)$", re.MULTILINE)
FENCE_RE = re.compile(r"(?ms)^\s*```.*?^\s*```")
SPAN_RE = re.compile(r"`+[^`]*?`+")
SCHEME_RE = re.compile(r"^[a-z][a-z0-9+.-]*:", re.IGNORECASE)


def blank(match: re.Match[str]) -> str:
    """The match with its non-newline characters replaced, so line numbers survive the stripping."""
    return re.sub(r"[^\n]", " ", match.group(0))


def links(text: str) -> list[tuple[int, str]]:
    """(line, destination) for every `[text](destination)` outside code, on the text with code blanked."""
    stripped = SPAN_RE.sub(blank, FENCE_RE.sub(blank, text))
    return [(stripped.count("\n", 0, m.start()) + 1, m.group(1).strip()) for m in LINK_RE.finditer(stripped)]


def slug(heading: str) -> str:
    """GitHub's heading id: lower case, spaces to '-', every other non-word character but '-' dropped."""
    return re.sub(r"[^\w-]", "", heading.strip().lower().replace(" ", "-"))


def pages(root: pathlib.Path) -> list[pathlib.Path]:
    return sorted(root.glob("docs/*.md"))


def targets(root: pathlib.Path) -> dict[str, tuple[str, int]]:
    """Target name -> (file, line) of its first definition, from the `target:` lines of Makefile and mk/*.mk."""
    found: dict[str, tuple[str, int]] = {}
    for path in [root / "Makefile", *sorted((root / "mk").glob("*.mk"))]:
        if not path.exists():
            continue
        text = path.read_text(encoding="utf-8")
        for match in RULE_RE.finditer(text):
            name = match.group(1)
            if TARGET_RE.match(name):
                found.setdefault(name, (str(path.relative_to(root)), text.count("\n", 0, match.start()) + 1))
    return found


def relative(path: pathlib.Path, root: pathlib.Path) -> str:
    return str(path.relative_to(root))


def check(root: pathlib.Path) -> list[str]:
    """Every finding, as 'file:line: what is wrong', sorted by file and line."""
    findings: list[tuple[str, int, str]] = []
    docs = pages(root)
    readme = root / "README.md"
    if readme.exists():
        indexed = {(readme.parent / dest.partition("#")[0]).resolve() for _, dest in links(readme.read_text(encoding="utf-8"))
                   if dest and not dest.startswith("#") and not SCHEME_RE.match(dest)}
        for page in docs:
            if page.resolve() not in indexed:
                findings.append((relative(page, root), 1, "not linked from README.md"))
    else:
        findings.append(("README.md", 1, "README.md is missing"))
    docs_text = "\n".join(page.read_text(encoding="utf-8") for page in docs)
    for name, (file, line) in targets(root).items():
        if not re.search(rf"make {re.escape(name)}(?:[ `\n]|$)", docs_text):
            findings.append((file, line, f"target {name} is named in no docs/*.md page"))
    for path in [root / name for name in LINK_FILES] + docs + sorted(root.glob("todo/*.md")):
        if not path.exists():
            continue
        for line, dest in links(path.read_text(encoding="utf-8")):
            if not dest or dest.startswith("#") or SCHEME_RE.match(dest):
                continue
            target = (path.parent / dest.partition("#")[0]).resolve()
            if not target.exists():
                findings.append((relative(path, root), line, f"link {dest}: no such file"))
                continue
            anchor = dest.partition("#")[2]
            if anchor and target.suffix == ".md":
                headings = {slug(h) for h in HEADING_RE.findall(target.read_text(encoding="utf-8"))}
                if anchor not in headings:
                    findings.append((relative(path, root), line, f"link {dest}: no such heading in {target.name}"))
    findings.sort()
    return [f"{path}:{line}: {message}" for path, line, message in findings]


def main(root: pathlib.Path = ROOT) -> int:
    findings = check(root)
    if findings:
        for finding in findings:
            print(finding, file=sys.stderr)
        return 1
    print(f"docs-check: {len(pages(root))} files, {len(targets(root))} targets, every link resolves")
    return 0


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true", help="check only, write nothing — the gate's mode, and the only one")
    ap.parse_args()
    sys.exit(main())
