"""Regression checks for scripts/lint.py: the fail-fast steps, and the skip that must not read as success.

The tools are replaced by a fake `run` that records the argv and answers a scripted exit status, `shutil.which` by a
lookup that answers "present" unless a case says otherwise, and the lint tree's `compile_commands.json` plus the
other OS's twins are written into a temporary tree; each case drives `main()` from there.
"""

import contextlib
import importlib.util
import io
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

SCRIPT = Path(__file__).parents[1] / "lint.py"
SPEC = importlib.util.spec_from_file_location("lint", SCRIPT)
lint = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(lint)

PRESET = "clang-22-libcxx-debug"
FORMAT = ["clang-format-22", "--dry-run", "--Werror", "lib/a.cpp", "lib/b.cpp"]
CONFIGURE = ["make", "configure", f"PRESET={PRESET}"]
BUILD = ["cmake", "--build", "--preset", PRESET, "--parallel", "--target", "all", "--", "-k", "0"]
TWIN = "lib/shared/platform/src/win32/plain.cpp"


class FakeTools:
    """Answers each invocation with the next scripted status (0 once the script runs out)."""

    def __init__(self, *statuses: int) -> None:
        self.statuses = list(statuses)
        self.commands: list[list[str]] = []

    def __call__(self, cmd: list[str]) -> int:
        self.commands.append(cmd)
        return self.statuses.pop(0) if self.statuses else 0


def make_argv(*, sources: tuple[str, ...] = ("lib/a.cpp",), twins: tuple[str, ...] = ()) -> list[str]:
    return [
        f"--preset={PRESET}", "--targets", "all",
        "--clang-format=clang-format-22", "--clang-tidy=clang-tidy-22", "--clangxx=clang++-22",
        "--format-files", "lib/a.cpp", "lib/b.cpp",
        "--sources", *sources,
        "--twins", *twins,
    ]


def write_db(root: Path, *entries: dict) -> None:
    path = root / "build" / PRESET / "compile_commands.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(list(entries)), encoding="utf-8")


class LintTests(unittest.TestCase):
    def run_main(self, tmp: Path, tools: FakeTools, script_argv: list[str], which=None) -> tuple[int, str]:
        out, err = io.StringIO(), io.StringIO()
        with (
            patch.object(lint, "run", tools),
            patch.object(lint.shutil, "which", which or (lambda tool: f"/tools/{tool}")),
            patch.object(lint.sys, "argv", ["lint.py", *script_argv]),
            contextlib.chdir(tmp),
            contextlib.redirect_stdout(out),
            contextlib.redirect_stderr(err),
        ):
            status = lint.main()
        return status, out.getvalue() + err.getvalue()

    def test_a_missing_tool_is_a_skip_only_with_the_flag(self) -> None:
        for skip in (True, False):
            with self.subTest(skip=skip), tempfile.TemporaryDirectory() as tmp:
                tools = FakeTools()
                which = lambda tool: None if tool == "clang-tidy-22" else f"/tools/{tool}"
                script_argv = [*make_argv(), *(["--skip-if-missing"] if skip else [])]
                status, output = self.run_main(Path(tmp), tools, script_argv, which)
                self.assertEqual(status, 0 if skip else 1)
                self.assertIn(f"{'SKIP' if skip else 'ERROR'}: lint tools not found: clang-tidy-22", output)
                self.assertEqual(tools.commands, [])

    def test_a_formatting_failure_stops_before_the_lint_tree_is_configured(self) -> None:
        tools = FakeTools(1)
        with tempfile.TemporaryDirectory() as tmp:
            status, _ = self.run_main(Path(tmp), tools, make_argv())
        self.assertEqual(status, 1)
        self.assertEqual(tools.commands, [FORMAT])

    def test_a_configure_failure_stops_before_the_database_is_read(self) -> None:
        tools = FakeTools(0, 2)
        with tempfile.TemporaryDirectory() as tmp:
            status, _ = self.run_main(Path(tmp), tools, make_argv())
        self.assertEqual(status, 2)
        self.assertEqual(tools.commands, [FORMAT, CONFIGURE])

    def test_a_source_in_no_target_fails_by_name_before_anything_is_built(self) -> None:
        tools = FakeTools()
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write_db(root, {"file": "lib/a.cpp"})
            status, output = self.run_main(root, tools, make_argv(sources=("lib/a.cpp", "lib/b.cpp")))
        self.assertEqual(status, 1)
        self.assertIn("lib/b.cpp is in no CMake target, clang-tidy cannot see it", output)
        self.assertEqual(tools.commands, [FORMAT, CONFIGURE])

    def test_an_os_twin_is_skipped_and_a_plain_twin_that_fails_returns_its_status(self) -> None:
        tools = FakeTools(0, 0, 1)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write_db(root, {"file": "lib/a.cpp"})
            win32 = root / "lib" / "shared" / "platform" / "src" / "win32"
            win32.mkdir(parents=True)
            (win32 / "has_windows.cpp").write_text("#include <windows.h>\n", encoding="utf-8")
            (win32 / "plain.cpp").write_text("#include <string>\n", encoding="utf-8")
            twins = ("lib/shared/platform/src/win32/has_windows.cpp", TWIN)
            status, output = self.run_main(root, tools, make_argv(twins=twins))
        self.assertEqual(status, 1)
        self.assertIn(f"{TWIN} (the other OS's half, in no target here) does not compile", output)
        self.assertEqual(tools.commands, [
            FORMAT, CONFIGURE,
            ["clang++-22", "-std=c++23", "-stdlib=libc++", "-fsyntax-only", "-I",
             "lib/shared/platform/include", TWIN],
        ])

    def test_a_failed_build_returns_its_status_before_the_output_check(self) -> None:
        tools = FakeTools(0, 0, 4)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write_db(root, {"file": "lib/a.cpp"})
            status, _ = self.run_main(root, tools, make_argv())
        self.assertEqual(status, 4)
        self.assertEqual(tools.commands, [FORMAT, CONFIGURE, BUILD])

    def test_an_object_missing_from_the_tree_fails_by_name(self) -> None:
        tools = FakeTools()
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write_db(root, {"file": "lib/a.cpp", "output": "build/obj/a.o"})
            status, output = self.run_main(root, tools, make_argv())
        self.assertEqual(status, 1)
        self.assertIn("build/obj/a.o was not built, add its target to LINT_TARGETS", output)
        self.assertEqual(tools.commands, [FORMAT, CONFIGURE, BUILD])

    def test_every_step_that_can_pass_returns_zero(self) -> None:
        tools = FakeTools()
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write_db(root, {"file": "lib/a.cpp", "output": "build/obj/a.o"})
            (root / "build" / "obj").mkdir(parents=True)
            (root / "build" / "obj" / "a.o").write_text("", encoding="utf-8")
            status, output = self.run_main(root, tools, make_argv())
        self.assertEqual((status, output), (0, ""))
        self.assertEqual(tools.commands, [FORMAT, CONFIGURE, BUILD])


if __name__ == "__main__":
    unittest.main()
