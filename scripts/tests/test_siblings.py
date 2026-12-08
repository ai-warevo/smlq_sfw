"""Regression checks for scripts/siblings.py: the clone, the describe line and every exit path.

Git is replaced by a fake `run` that records the argv and answers a scripted (status, stdout) or raises; each case
drives `main()` from a temporary directory whose sibling folders it creates, so no real repository is cloned.
"""

import contextlib
import importlib.util
import io
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

SCRIPT = Path(__file__).parents[1] / "siblings.py"
SPEC = importlib.util.spec_from_file_location("siblings", SCRIPT)
siblings = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(siblings)


class FakeGit:
    """Answers each invocation with the next scripted (status, stdout), or raises it when it is an exception."""

    def __init__(self, *answers: tuple[int, str] | Exception) -> None:
        self.answers = list(answers)
        self.commands: list[tuple[list[str], bool]] = []

    def __call__(self, cmd: list[str], capture: bool = False) -> subprocess.CompletedProcess[str]:
        self.commands.append((cmd, capture))
        answer = self.answers.pop(0)
        if isinstance(answer, Exception):
            raise answer
        status, stdout = answer
        return subprocess.CompletedProcess(cmd, status, stdout)


class SiblingsTests(unittest.TestCase):
    def run_main(self, root: Path, git: FakeGit) -> tuple[int, str]:
        repo = root / "repo"
        repo.mkdir(exist_ok=True)
        out, err = io.StringIO(), io.StringIO()
        with (
            patch.object(siblings, "run", git),
            contextlib.chdir(repo),
            contextlib.redirect_stdout(out),
            contextlib.redirect_stderr(err),
        ):
            status = siblings.main()
        return status, out.getvalue() + err.getvalue()

    def test_both_present_is_two_describes_and_one_line(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "tpl").mkdir()
            (root / "tobus").mkdir()
            git = FakeGit((0, "abc123\n"), (0, "def456 dirty\n"))
            status, output = self.run_main(root, git)
        self.assertEqual((status, output), (0, "siblings: tpl=abc123 tobus=def456 dirty\n"))
        self.assertEqual(git.commands, [
            (["git", "-C", "../tpl", "describe", "--always", "--dirty"], True),
            (["git", "-C", "../tobus", "describe", "--always", "--dirty"], True),
        ])

    def test_a_missing_sibling_is_cloned_before_it_is_described(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "tobus").mkdir()
            git = FakeGit((0, ""), (0, "tpl123\n"), (0, "def456\n"))
            status, output = self.run_main(root, git)
        self.assertEqual((status, output), (0, "siblings: tpl=tpl123 tobus=def456\n"))
        self.assertEqual(git.commands[0], (["git", "clone", siblings.SIBLINGS["tpl"], "../tpl"], False))

    def test_a_failed_clone_returns_one_and_stops(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            git = FakeGit((4, ""))
            status, output = self.run_main(Path(tmp), git)
        self.assertEqual((status, output), (1, ""))
        self.assertEqual(len(git.commands), 1)

    def test_git_not_on_path_returns_one_with_the_error(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            git = FakeGit(OSError("git is not installed"))
            status, output = self.run_main(Path(tmp), git)
        self.assertEqual(status, 1)
        self.assertIn("ERROR: git: git is not installed", output)

    def test_an_unresolvable_commit_is_printed_empty_and_is_not_a_failure(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "tpl").mkdir()
            (root / "tobus").mkdir()
            status, output = self.run_main(root, FakeGit((1, ""), (0, "tob789\n")))
        self.assertEqual((status, output), (0, "siblings: tpl= tobus=tob789\n"))


if __name__ == "__main__":
    unittest.main()
