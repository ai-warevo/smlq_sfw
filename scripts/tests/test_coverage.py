"""Regression checks for scripts/coverage.py: the four steps in order, and every exit path.

The tools are replaced by a fake `run` that records the argv and answers a scripted exit status, and `shutil.which`
by a lookup that answers "present" unless a case says otherwise; each case drives `main()` in a temporary tree.
"""

import contextlib
import importlib.util
import io
import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

SCRIPT = Path(__file__).parents[1] / "coverage.py"
SPEC = importlib.util.spec_from_file_location("coverage", SCRIPT)
coverage = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(coverage)

PRESET = "gcc-15-coverage"
GCOV = "/usr/bin/gcov"
FILTERS = ("app", "lib")
EXCLUDES = ("app/src/main.cpp",)


class FakeTools:
    """Answers each invocation with the next scripted status (0 once the script runs out)."""

    def __init__(self, *statuses: int) -> None:
        self.statuses = list(statuses)
        self.commands: list[list[str]] = []

    def __call__(self, cmd: list[str]) -> int:
        self.commands.append(cmd)
        return self.statuses.pop(0) if self.statuses else 0


def argv(tmp: Path) -> list[str]:
    return [
        "coverage.py", f"--preset={PRESET}", f"--gcov={GCOV}",
        "--filters", *FILTERS, "--excludes", *EXCLUDES,
        f"--xml={tmp / 'coverage.xml'}", f"--html={tmp / 'html'}",
        "--", "--print-summary",
    ]


class CoverageTests(unittest.TestCase):
    def run_main(self, tmp: Path, tools: FakeTools, which=None) -> tuple[int, str]:
        out, err = io.StringIO(), io.StringIO()
        with (
            patch.object(coverage, "run", tools),
            patch.object(coverage.shutil, "which", which or (lambda tool: f"/tools/{tool}")),
            patch.object(coverage.sys, "argv", argv(tmp)),
            contextlib.chdir(tmp),
            contextlib.redirect_stdout(out),
            contextlib.redirect_stderr(err),
        ):
            status = coverage.main()
        return status, out.getvalue() + err.getvalue()

    def test_a_missing_tool_fails_before_anything_runs(self) -> None:
        for missing in ("gcovr", GCOV):
            with self.subTest(missing=missing), tempfile.TemporaryDirectory() as tmp:
                tools = FakeTools()
                which = lambda tool: None if tool == missing else f"/tools/{tool}"
                status, output = self.run_main(Path(tmp), tools, which)
                self.assertEqual(status, 1)
                self.assertIn(f"ERROR: {missing} not found", output)
                self.assertEqual(tools.commands, [])

    def test_a_failed_build_returns_its_status_and_runs_no_test(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tools = FakeTools(5)
            status, _ = self.run_main(Path(tmp), tools)
        self.assertEqual(status, 5)
        self.assertEqual(tools.commands, [["make", "build", f"PRESET={PRESET}"]])

    def test_a_failed_test_run_returns_its_status_and_runs_no_report(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tools = FakeTools(0, 6)
            status, output = self.run_main(Path(tmp), tools)
        self.assertEqual(status, 6)
        self.assertNotIn("Coverage report", output)
        self.assertEqual(tools.commands, [
            ["make", "build", f"PRESET={PRESET}"],
            ["make", "ctest-only", f"PRESET={PRESET}", "CTEST_JOBS="],
        ])

    def test_a_failed_report_returns_its_status_without_claiming_one(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tools = FakeTools(0, 0, 3)
            status, output = self.run_main(Path(tmp), tools)
        self.assertEqual(status, 3)
        self.assertNotIn("Coverage report", output)

    def test_a_clean_run_deletes_the_old_counters_and_reports_every_input(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tree = root / "build" / PRESET
            tree.mkdir(parents=True)
            stale_counter = tree / "core.gcda"
            stale_counter.write_text("", encoding="utf-8")
            (root / "coverage.xml").write_text("<stale/>", encoding="utf-8")
            (root / "html").mkdir()
            (root / "html" / "index.html").write_text("stale", encoding="utf-8")
            tools = FakeTools()
            status, output = self.run_main(root, tools)
            self.assertFalse(stale_counter.exists())
            self.assertFalse((root / "coverage.xml").exists())
            self.assertTrue((root / "html").is_dir())
        self.assertEqual((status, output), (0, f"Coverage report: {root / 'html' / 'index.html'}\n"))
        self.assertEqual(tools.commands[-1], [
            "gcovr", "--root", ".", str(Path("build") / PRESET), "--gcov-executable", GCOV,
            *(part for path in FILTERS for part in ("--filter", os.path.join(root, path))),
            *(part for path in EXCLUDES for part in ("--exclude", os.path.join(root, path))),
            "--print-summary",
            "--xml", str(root / "coverage.xml"), "--html-details", str(root / "html" / "index.html"),
        ])


if __name__ == "__main__":
    unittest.main()
