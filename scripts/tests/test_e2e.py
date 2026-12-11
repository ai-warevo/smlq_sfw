"""Regression checks for scripts/e2e.py: the list, the selection and the usage errors; no harness is started."""

import contextlib
import importlib.util
import io
import pathlib
import sys
import unittest

SCRIPT = pathlib.Path(__file__).parents[1] / "e2e.py"
SPEC = importlib.util.spec_from_file_location("e2e", SCRIPT)
e2e = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
sys.modules[SPEC.name] = e2e
SPEC.loader.exec_module(e2e)


class RunnerTests(unittest.TestCase):
    def run_main(self, argv: list[str]) -> tuple[int, str, str]:
        stdout, stderr = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            code = e2e.main(argv)
        return code, stdout.getvalue(), stderr.getvalue()

    def test_a_list_prints_the_catalog_and_its_manual_cases(self) -> None:
        code, out, err = self.run_main(["--list"])
        self.assertEqual((code, err), (0, ""))
        self.assertIn("103 cases:", out)
        self.assertIn("4 manual-live", out)
        self.assertIn("E2E-ACCESS-09", out)
        self.assertIn("MANUAL", out)

    def test_a_selection_with_no_case_is_a_usage_error(self) -> None:
        code, _, err = self.run_main(["--only", "E2E-NOPE-"])
        self.assertEqual(code, 2)
        self.assertIn("no case matches the selection", err)

    def test_a_manual_only_selection_runs_nothing(self) -> None:
        code, out, err = self.run_main(["--only", "E2E-ACCESS-09"])
        self.assertEqual((code, err), (0, ""))
        self.assertIn("0/0 selected cases passed", out)
        self.assertIn("1 manual-live", out)


if __name__ == "__main__":
    unittest.main()
