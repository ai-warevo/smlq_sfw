"""Regression checks for scripts/docs_check.py: the three findings and the two rules the real tree depends on.

Each case builds a throwaway repository — a README, docs pages, a tiny mk/ module — and runs the script against it,
asserting on what it did: the exit code, the summary, and the message naming the offending path. Never a copy of
the script's logic.
"""

import contextlib
import importlib.util
import io
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).parents[1] / "docs_check.py"
SPEC = importlib.util.spec_from_file_location("docs_check", SCRIPT)
docs_check = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(docs_check)


class DocsCheckTests(unittest.TestCase):
    def run_check(self, files: dict[str, str]) -> tuple[int, str, str]:
        """Run the script against a temporary repository made of `files`; the exit code, stdout, stderr."""
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name, text in files.items():
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding="utf-8")
            out, err = io.StringIO(), io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                code = docs_check.main(root)
        return code, out.getvalue(), err.getvalue()

    def test_a_page_readme_does_not_link_is_a_finding(self) -> None:
        code, _, err = self.run_check({"README.md": "# Docs\n", "docs/x.md": "# X\n"})
        self.assertEqual(code, 1)
        self.assertIn("docs/x.md:1: not linked from README.md", err)

    def test_an_undocumented_target_is_a_finding(self) -> None:
        """`make local-other` mentions another target: a mention of a longer name must not document this one."""
        code, _, err = self.run_check({
            "README.md": "[x](docs/index.md)\n",
            "docs/index.md": "# Index\n\n`make local-other` is somewhere else.\n",
            "mk/x.mk": ".PHONY: local-thing\n\nlocal-thing:\n\t@echo hi\n",
        })
        self.assertEqual(code, 1)
        self.assertIn("mk/x.mk:3: target local-thing is named in no docs/*.md page", err)

    def test_a_missing_link_target_is_a_finding(self) -> None:
        code, _, err = self.run_check({
            "README.md": "[x](docs/index.md)\n",
            "docs/index.md": "# Index\n\n[l](missing.md)\n",
        })
        self.assertEqual(code, 1)
        self.assertIn("docs/index.md:3: link missing.md: no such file", err)

    def test_a_missing_anchor_is_a_finding(self) -> None:
        code, _, err = self.run_check({
            "README.md": "[x](docs/index.md)\n",
            "docs/index.md": "# Index\n\n[l](DEVELOPMENT.md#no-such-heading)\n",
            "docs/DEVELOPMENT.md": "# Development\n\n## Build loop\n",
        })
        self.assertEqual(code, 1)
        self.assertIn("docs/index.md:3: link DEVELOPMENT.md#no-such-heading: no such heading in DEVELOPMENT.md", err)

    def test_a_clean_tree_passes_with_the_summary(self) -> None:
        code, out, err = self.run_check({
            "README.md": "[i](docs/index.md) and [d](docs/DEVELOPMENT.md)\n",
            "docs/index.md": "# Index\n\nSee [Development](DEVELOPMENT.md#build-loop) and `make local-thing`.\n",
            "docs/DEVELOPMENT.md": "# Development\n\n## Build loop\n",
            "mk/x.mk": "local-thing:\n\t@echo hi\n",
        })
        self.assertEqual((code, err), (0, ""))
        self.assertEqual(out, "docs-check: 2 files, 1 targets, every link resolves\n")

    def test_a_link_quoted_in_backticks_is_not_checked(self) -> None:
        """The backlog tasks quote links a future change writes; Doxyfile excludes them for the same reason."""
        code, _, err = self.run_check({
            "README.md": "[x](docs/index.md)\n",
            "docs/index.md": "# Index\n\nA page gains `[Debt](docs/DEBT.md)` later.\n",
        })
        self.assertEqual(code, 0, err)


if __name__ == "__main__":
    unittest.main()
