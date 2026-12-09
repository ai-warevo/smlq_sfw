"""Regression checks for scripts/deps.py: the two Conan command shapes and every exit path.

Conan itself is replaced by a fake `run` that records the argv and answers a scripted exit status; each case drives
`main()` with `sys.argv` patched into a temporary directory and asserts on the commands issued, the exit code, the
diagnostics and the files created — what the script did, never a copy of it.
"""

import contextlib
import importlib.util
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

SCRIPT = Path(__file__).parents[1] / "deps.py"
SPEC = importlib.util.spec_from_file_location("deps", SCRIPT)
deps = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(deps)

PROFILE = "conan/profiles/clang-22-libcxx"
BUILD_TYPE = "Debug"


class FakeConan:
    """Answers each invocation with the next scripted status (0 once the script runs out)."""

    def __init__(self, *statuses: int) -> None:
        self.statuses = list(statuses)
        self.commands: list[list[str]] = []

    def __call__(self, cmd: list[str]) -> int:
        self.commands.append(cmd)
        return self.statuses.pop(0) if self.statuses else 0


class DepsTests(unittest.TestCase):
    def run_main(self, tmp: Path, conan: FakeConan, argv: list[str]) -> tuple[int, str]:
        out, err = io.StringIO(), io.StringIO()
        with (
            patch.object(deps, "run", conan),
            patch.object(deps.sys, "argv", ["deps.py", *argv]),
            contextlib.chdir(tmp),
            contextlib.redirect_stdout(out),
            contextlib.redirect_stderr(err),
        ):
            status = deps.main()
        return status, out.getvalue() + err.getvalue()

    def create_argv(self, *recipes: str) -> list[str]:
        return ["create", *recipes, f"--profile={PROFILE}", f"--build-type={BUILD_TYPE}"]

    def install_argv(self, tmp: Path) -> list[str]:
        return [
            "install", f"--file={tmp / 'conanfile.py'}", f"--lockfile={tmp / 'conan.lock'}",
            "--build=missing", f"--output={tmp / 'out'}", "--preset=clang-22-libcxx-debug",
            f"--profile={PROFILE}", f"--build-type={BUILD_TYPE}",
        ]

    def test_create_runs_every_recipe_and_returns_zero(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            conan = FakeConan()
            status, output = self.run_main(Path(tmp), conan, self.create_argv("recipes/tpl", "recipes/ext"))
        self.assertEqual((status, output), (0, "conan create recipes/tpl\nconan create recipes/ext\n"))
        self.assertEqual(
            conan.commands,
            [
                ["conan", "create", "recipes/tpl", f"-pr:a={PROFILE}", "-s", f"build_type={BUILD_TYPE}",
                 "--build=missing"],
                ["conan", "create", "recipes/ext", f"-pr:a={PROFILE}", "-s", f"build_type={BUILD_TYPE}",
                 "--build=missing"],
            ],
        )

    def test_create_stops_at_the_first_recipe_that_fails_with_its_status(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            conan = FakeConan(7)
            status, output = self.run_main(Path(tmp), conan, self.create_argv("recipes/tpl", "recipes/ext"))
        self.assertEqual((status, output), (7, "conan create recipes/tpl\n"))
        self.assertEqual(len(conan.commands), 1)

    def test_install_creates_the_output_folder_and_returns_zero(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            conan = FakeConan()
            status, output = self.run_main(root, conan, self.install_argv(root))
            self.assertTrue((root / "out").is_dir())
        self.assertEqual((status, output), (0, "conan install (clang-22-libcxx-debug)\n"))
        self.assertEqual(conan.commands, [[
            "conan", "install", str(root / "conanfile.py"), f"--lockfile={root / 'conan.lock'}",
            "--lockfile-partial", f"-pr:a={PROFILE}", "-s", f"build_type={BUILD_TYPE}",
            f"--output-folder={root / 'out'}", "--build=missing",
        ]])

    def test_install_failure_returns_the_status_and_names_the_preset(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            status, output = self.run_main(root, FakeConan(2), self.install_argv(root))
        self.assertEqual(status, 2)
        self.assertIn("Package installation failed for PRESET=clang-22-libcxx-debug", output)
        self.assertIn("--build=missing", output)

    def test_run_reports_a_tool_missing_from_path_as_127(self) -> None:
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            status = deps.run(["smlq-sfw-no-such-tool"])
        self.assertEqual(status, 127)
        self.assertIn("ERROR: smlq-sfw-no-such-tool not found on PATH", err.getvalue())

    def test_run_keeps_successful_output_back_and_replays_a_failing_one(self) -> None:
        succeeds = [sys.executable, "-c", "print('kept back')"]
        fails = [sys.executable, "-c", "print('third-party warning'); raise SystemExit(3)"]
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            self.assertEqual(deps.run(succeeds), 0)
            self.assertEqual(deps.run(fails), 3)
        self.assertEqual(out.getvalue(), "")
        self.assertNotIn("kept back", err.getvalue())
        self.assertIn("third-party warning", err.getvalue())

    def test_a_conan_generated_user_presets_file_is_removed_and_a_hand_written_one_kept(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            generated, hand_written, unreadable = root / "a.json", root / "b.json", root / "c.json"
            generated.write_text(json.dumps({"vendor": {"conan": {}}, "include": []}), encoding="utf-8")
            hand_written.write_text(json.dumps({"version": 6}), encoding="utf-8")
            unreadable.write_text("{not json", encoding="utf-8")
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                for path in (generated, hand_written, unreadable, root / "absent.json"):
                    deps.remove_stale_conan_user_presets(path)
            self.assertFalse(generated.exists())
            self.assertTrue(hand_written.exists())
            self.assertTrue(unreadable.exists())
            self.assertIn(f"Removed {generated}", out.getvalue())


if __name__ == "__main__":
    unittest.main()
