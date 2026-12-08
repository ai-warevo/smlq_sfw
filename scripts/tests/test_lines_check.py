"""Regression checks for scripts/lines_check.py: the 500-line ceiling, the extensions it covers, and the tree.

Every case builds a throwaway repository in a temporary directory (`app/` and `lib/` with files of a chosen length)
and drives `main()` — what the script did, never a copy of it.
"""

import contextlib
import importlib.util
import io
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).parents[1] / "lines_check.py"
SPEC = importlib.util.spec_from_file_location("lines_check", SCRIPT)
lines_check = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(lines_check)

CEILING = lines_check.MAX_LINES
DIRECTIVE = "split it along its responsibility, never compress it to fit"
# The extension list the rule names, restated here so a member dropped from the script fails a test.
DOCUMENTED_SUFFIXES = {
    ".cpp", ".cc", ".cxx", ".c++", ".cp", ".C",
    ".hpp", ".hh", ".hxx", ".h++", ".hp", ".h", ".H",
    ".inl", ".ipp", ".tpp", ".txx",
    ".ixx", ".cppm", ".ccm", ".cxxm", ".c++m", ".mpp",
}


def repo(tmp: str, files: dict[str, str | int]) -> Path:
    """The temporary repository: one file per entry, an int meaning that many numbered lines."""
    root = Path(tmp)
    for name, content in files.items():
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content if isinstance(content, str) else "// line\n" * content, encoding="utf-8")
    return root


class LinesCheckTests(unittest.TestCase):
    def run_main(self, root: Path) -> tuple[int, str, str]:
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            status = lines_check.main(root)
        return status, out.getvalue(), err.getvalue()

    def test_a_tree_under_the_ceiling_passes_with_the_file_count(self) -> None:
        files = {"app/main.cpp": 3, "lib/x/a.hpp": 10, "lib/x/tests/a_test.cpp": CEILING}
        with tempfile.TemporaryDirectory() as tmp:
            status, out, err = self.run_main(repo(tmp, files))
        self.assertEqual((status, err), (0, ""))
        self.assertEqual(out, f"lines-check: 3 files, every one at or below {CEILING} lines\n")

    def test_a_file_one_line_over_the_ceiling_fails_and_names_the_split(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            status, out, err = self.run_main(repo(tmp, {"lib/x/big.cpp": CEILING + 1}))
        self.assertEqual((status, out), (1, ""))
        self.assertEqual(len(err.splitlines()), 1)
        self.assertIn(f"lib/x/big.cpp: {CEILING + 1} lines", err)
        self.assertIn(DIRECTIVE, err)

    def test_the_last_line_counts_without_a_final_newline(self) -> None:
        exactly = "// line\n" * (CEILING - 1) + "// line"
        over = "// line\n" * CEILING + "// line"
        for content, wanted in ((exactly, (0, "")), (over, (1, f"lib/x/no_newline.cpp: {CEILING + 1} lines"))):
            with self.subTest(lines=content.count("\n") + 1), tempfile.TemporaryDirectory() as tmp:
                status, _, err = self.run_main(repo(tmp, {"lib/x/no_newline.cpp": content}))
                self.assertEqual(status, wanted[0])
                self.assertIn(wanted[1], err)

    def test_a_header_is_held_to_the_same_ceiling(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            status, _, err = self.run_main(repo(tmp, {"lib/x/big.hpp": CEILING + 1}))
        self.assertEqual(status, 1)
        self.assertIn(f"lib/x/big.hpp: {CEILING + 1} lines", err)
        self.assertIn(DIRECTIVE, err)

    def test_every_documented_extension_counts(self) -> None:
        self.assertEqual(lines_check.SOURCE_SUFFIXES, DOCUMENTED_SUFFIXES)
        for suffix in sorted(DOCUMENTED_SUFFIXES):
            with self.subTest(suffix=suffix), tempfile.TemporaryDirectory() as tmp:
                status, _, err = self.run_main(repo(tmp, {f"lib/x/file{suffix}": CEILING + 1}))
                self.assertEqual(status, 1)
                self.assertIn(f"lib/x/file{suffix}: {CEILING + 1} lines", err)

    def test_a_cpp_file_outside_app_and_lib_is_ignored(self) -> None:
        files = {"scripts/big.cpp": CEILING + 1, "cmake/big.hpp": CEILING + 1, "app/main.cpp": 1}
        with tempfile.TemporaryDirectory() as tmp:
            status, out, err = self.run_main(repo(tmp, files))
        self.assertEqual((status, err), (0, ""))
        self.assertEqual(out, f"lines-check: 1 files, every one at or below {CEILING} lines\n")

    def test_an_extension_the_rule_does_not_name_is_ignored(self) -> None:
        files = {
            "app/legacy.c": CEILING + 1,  # C is not C++
            "lib/x.hpp.bak": CEILING + 1,
            "lib/notes.md": CEILING + 1,
            "app/CMakeLists.txt": CEILING + 1,
        }
        with tempfile.TemporaryDirectory() as tmp:
            status, out, err = self.run_main(repo(tmp, files))
        self.assertEqual((status, err), (0, ""))
        self.assertEqual(out, f"lines-check: 0 files, every one at or below {CEILING} lines\n")

    def test_one_line_per_offender_sorted_by_path(self) -> None:
        files = {"lib/b.cpp": CEILING + 1, "app/a.cpp": CEILING + 2}
        with tempfile.TemporaryDirectory() as tmp:
            status, _, err = self.run_main(repo(tmp, files))
        self.assertEqual(status, 1)
        self.assertEqual(err.splitlines(), [
            f"app/a.cpp: {CEILING + 2} lines — over the {CEILING}-line ceiling; {DIRECTIVE}",
            f"lib/b.cpp: {CEILING + 1} lines — over the {CEILING}-line ceiling; {DIRECTIVE}",
        ])


if __name__ == "__main__":
    unittest.main()
