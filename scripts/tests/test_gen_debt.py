"""Regression checks for scripts/gen_debt.py: the marker format, and the two ways the page drifts from the markers.

Every case builds a throwaway repository in a temporary directory (`app/` and `lib/` with markers, `docs/DEBT.md`
written by the generator) and drives `main()` — what the script did, never a copy of it.
"""

import contextlib
import importlib.util
import io
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).parents[1] / "gen_debt.py"
SPEC = importlib.util.spec_from_file_location("gen_debt", SCRIPT)
gen_debt = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(gen_debt)

MARKER = "/* ponytail: {ceiling} — {upgrade} */\n"


def repo(tmp: str, files: dict[str, str]) -> Path:
    """The temporary repository: one file per entry, parent directories created."""
    root = Path(tmp)
    for name, text in files.items():
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
    return root


class DebtTests(unittest.TestCase):
    def run_main(self, root: Path, check_only: bool) -> tuple[int, str]:
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            status = gen_debt.main(root, check_only)
        return status, out.getvalue() + err.getvalue()

    def test_write_lists_every_marker_sorted_by_path_and_the_check_then_passes(self) -> None:
        files = {
            "lib/one.cpp": MARKER.format(ceiling="a fixed 3 s", upgrade="a setting when an operator tunes it."),
            "lib/two.cpp": "#include <string>\n"
            + MARKER.format(ceiling="a third part is lost", upgrade="queue it if a feature needs more.")
            + MARKER.format(ceiling="3 lines over the ceiling", upgrade="split the tables when next touched."),
            "app/three/main.cpp": MARKER.format(ceiling="echo does nothing", upgrade="implement echo-off there."),
            "lib/not-a-source.txt": "ponytail: not scanned — only the C/C++ tree is.\n",
        }
        with tempfile.TemporaryDirectory() as tmp:
            root = repo(tmp, files)
            status, output = self.run_main(root, False)
            page = (root / "docs" / "DEBT.md").read_text(encoding="utf-8")
            checked, check_output = self.run_main(root, True)
        self.assertEqual((status, output), (0, "wrote docs/DEBT.md (4 markers)\n"))
        self.assertEqual((checked, check_output), (0, "docs/DEBT.md is current (4 markers)\n"))
        self.assertIn("4 markers", page)
        self.assertLess(page.index("`main.cpp`"), page.index("`one.cpp`"))
        self.assertLess(page.index("`one.cpp`"), page.index("`two.cpp`"))
        self.assertLess(page.index("lib/two.cpp:2"), page.index("lib/two.cpp:3"))
        self.assertIn("| `two.cpp` | `lib/two.cpp:3` | 3 lines over the ceiling | split the tables", page)

    def test_a_marker_out_of_format_is_reported_by_path_and_line(self) -> None:
        for check_only in (False, True):
            with self.subTest(check_only=check_only), tempfile.TemporaryDirectory() as tmp:
                root = repo(tmp, {"lib/format.cpp": "#include <string>\n/* ponytail: no em dash, no upgrade */\n"})
                status, output = self.run_main(root, check_only)
                self.assertEqual(status, 1)
                self.assertIn("lib/format.cpp:2: a marker is one line", output)
                self.assertFalse((root / "docs" / "DEBT.md").exists())

    def test_check_fails_when_a_marker_has_no_row(self) -> None:
        files = {
            "lib/kept.cpp": MARKER.format(ceiling="kept", upgrade="keep it."),
            "lib/lost.cpp": MARKER.format(ceiling="lost", upgrade="find it."),
        }
        with tempfile.TemporaryDirectory() as tmp:
            root = repo(tmp, files)
            self.run_main(root, False)
            page = root / "docs" / "DEBT.md"
            lines = [line for line in page.read_text(encoding="utf-8").splitlines() if "lib/lost.cpp" not in line]
            page.write_text("\n".join(lines) + "\n", encoding="utf-8")
            status, output = self.run_main(root, True)
        self.assertEqual(status, 1)
        self.assertIn("docs/DEBT.md: row for lib/lost.cpp:1 is missing", output)

    def test_check_fails_on_a_row_whose_marker_is_gone(self) -> None:
        files = {
            "lib/kept.cpp": MARKER.format(ceiling="kept", upgrade="keep it."),
            "lib/paid.cpp": MARKER.format(ceiling="paid", upgrade="it is done."),
        }
        with tempfile.TemporaryDirectory() as tmp:
            root = repo(tmp, files)
            self.run_main(root, False)
            (root / "lib" / "paid.cpp").write_text("/* the debt was paid; the marker went with it. */\n", encoding="utf-8")
            status, output = self.run_main(root, True)
        self.assertEqual(status, 1)
        self.assertIn("docs/DEBT.md: row for lib/paid.cpp:1, and there is no such marker", output)


if __name__ == "__main__":
    unittest.main()
