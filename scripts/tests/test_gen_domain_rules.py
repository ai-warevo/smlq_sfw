"""Regression checks for scripts/gen_domain_rules.py: the write, the stale catalog and a dangling pin.

The case and section names the rows pin are the environment: each case writes a temporary tree whose test sources
name them, patches `ROOT`/`OUT` onto it and drives `main()` — the real tree is never read and the real
`docs/DOMAIN_RULES.md` is never written.
"""

import contextlib
import importlib.util
import io
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

SCRIPT = Path(__file__).parents[1] / "gen_domain_rules.py"
SPEC = importlib.util.spec_from_file_location("gen_domain_rules", SCRIPT)
gen = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(gen)

PIN = "roster: default deny; a contact added or removed live is reported once per change"


def case_sources(omit_case: str | None = None) -> str:
    """A test source naming every case and section the rows pin, so `find_cases` resolves them all."""
    sections: dict[str, set[str | None]] = {}
    for *_, pins in gen.ROWS:
        for case, section in pins:
            sections.setdefault(case, set()).add(section)
    lines = []
    for case, names in sections.items():
        if case == omit_case:
            continue
        body = "".join(f"    SECTION({json.dumps(name)}) {{}}\n" for name in sorted(n for n in names if n))
        lines.append(f"TEST_CASE({json.dumps(case)}) {{\n{body}}}\n")
    return "".join(lines)


def repo(root: Path, omit_case: str | None = None) -> Path:
    """A throwaway repository: the docs directory the page is written into, and one fake test source."""
    (root / "docs").mkdir(parents=True, exist_ok=True)
    source = root / "lib" / "fake" / "tests" / "cases.cpp"
    source.parent.mkdir(parents=True, exist_ok=True)
    source.write_text(case_sources(omit_case), encoding="utf-8")
    return root


class DomainRulesTests(unittest.TestCase):
    def run_main(self, root: Path, check_only: bool) -> tuple[int, str]:
        out, err = io.StringIO(), io.StringIO()
        with (
            patch.object(gen, "ROOT", root),
            patch.object(gen, "OUT", root / "docs" / "DOMAIN_RULES.md"),
            contextlib.redirect_stdout(out),
            contextlib.redirect_stderr(err),
        ):
            status = gen.main(check_only)
        return status, out.getvalue() + err.getvalue()

    def test_write_then_check_reports_the_catalog_is_current(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = repo(Path(tmp))
            status, output = self.run_main(root, False)
            page = (root / "docs" / "DOMAIN_RULES.md").read_text(encoding="utf-8")
            checked, check_output = self.run_main(root, True)
        self.assertEqual(
            (status, output), (0, f"wrote docs/DOMAIN_RULES.md: {len(gen.ROWS)} rules, every reference resolved\n"))
        self.assertEqual(
            (checked, check_output),
            (0, f"rules-check: docs/DOMAIN_RULES.md is current ({len(gen.ROWS)} rules, every reference resolved)\n"))
        self.assertIn(f"{len(gen.ROWS)} rules: ", page)
        self.assertIn("| **RULE-ACCESS-01** |", page)
        self.assertIn("## Gaps", page)

    def test_check_fails_and_leaves_a_stale_document_alone(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = repo(Path(tmp))
            self.run_main(root, False)
            page = root / "docs" / "DOMAIN_RULES.md"
            page.write_text(page.read_text(encoding="utf-8") + "| an extra row |\n", encoding="utf-8")
            stale = page.read_text(encoding="utf-8")
            status, output = self.run_main(root, True)
            self.assertEqual(page.read_text(encoding="utf-8"), stale)
        self.assertEqual(status, 1)
        self.assertIn("docs/DOMAIN_RULES.md: stale — the rows generate a different document", output)

    def test_a_pin_whose_case_is_gone_fails_and_writes_nothing(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = repo(Path(tmp), omit_case=PIN)
            status, output = self.run_main(root, False)
            written = (root / "docs" / "DOMAIN_RULES.md").exists()
        self.assertEqual(status, 1)
        self.assertIn("docs/DOMAIN_RULES.md: dangling references", output)
        self.assertIn(f"unknown case '{PIN}'", output)
        self.assertFalse(written)


if __name__ == "__main__":
    unittest.main()
