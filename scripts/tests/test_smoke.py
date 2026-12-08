"""Regression checks for scripts/smoke.py: the two flags, and every way a binary can fail them.

The binary is replaced by a fake `run` that records the argv and answers a scripted (status, stdout) or raises the
error a missing executable raises; each case drives `main()` and asserts on the commands issued and the exit code.
"""

import contextlib
import importlib.util
import io
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

SCRIPT = Path(__file__).parents[1] / "smoke.py"
SPEC = importlib.util.spec_from_file_location("smoke", SCRIPT)
smoke = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(smoke)

VERSION = "1.2.3"
GOOD_VERSION = f"smlq_sfw {VERSION}\n"
GOOD_HELP = "usage: smlq_sfw [--config <path>]\n"


class FakeBinary:
    """Answers each invocation with the next scripted (status, stdout), or raises it when it is an exception."""

    def __init__(self, *answers: tuple[int, str] | Exception) -> None:
        self.answers = list(answers)
        self.commands: list[list[str]] = []

    def __call__(self, cmd: list[str]) -> subprocess.CompletedProcess[str]:
        self.commands.append(cmd)
        answer = self.answers.pop(0)
        if isinstance(answer, Exception):
            raise answer
        status, stdout = answer
        return subprocess.CompletedProcess(cmd, status, stdout)


class SmokeTests(unittest.TestCase):
    def run_main(self, tmp: Path, binary: FakeBinary) -> tuple[int, str]:
        out, err = io.StringIO(), io.StringIO()
        with (
            patch.object(smoke, "run", binary),
            patch.object(smoke.sys, "argv", ["smoke.py", str(tmp / "smlq_sfw"), VERSION]),
            contextlib.redirect_stdout(out),
            contextlib.redirect_stderr(err),
        ):
            status = smoke.main()
        return status, out.getvalue() + err.getvalue()

    def test_both_flags_pass(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            binary = FakeBinary((0, GOOD_VERSION), (0, GOOD_HELP))
            status, output = self.run_main(Path(tmp), binary)
        self.assertEqual((status, output), (0, f"SMOKE PASSED ({Path(tmp) / 'smlq_sfw'})\n"))
        self.assertEqual([cmd[1] for cmd in binary.commands], ["--version", "--help"])

    def test_version_must_be_a_whole_line_and_stops_before_help(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            binary = FakeBinary((0, f"{GOOD_VERSION.strip()}-rc1\n"))
            status, output = self.run_main(Path(tmp), binary)
        self.assertEqual(status, 1)
        self.assertIn("does not print 'smlq_sfw 1.2.3'", output)
        self.assertIn("smlq_sfw 1.2.3-rc1", output)
        self.assertEqual(len(binary.commands), 1)

    def test_a_nonzero_status_is_named_before_a_missing_line(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            status, output = self.run_main(Path(tmp), FakeBinary((3, GOOD_VERSION)))
        self.assertEqual(status, 1)
        self.assertIn("exited with status 3", output)
        self.assertNotIn("does not print", output)

    def test_a_signal_is_named(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            status, output = self.run_main(Path(tmp), FakeBinary((-11, "")))
        self.assertEqual(status, 1)
        self.assertIn("killed by signal 11", output)

    def test_a_binary_that_cannot_start_names_the_flag(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            binary = FakeBinary(FileNotFoundError("No such file or directory"))
            status, output = self.run_main(Path(tmp), binary)
        self.assertEqual(status, 1)
        self.assertIn("--version: No such file or directory", output)
        self.assertEqual([cmd[1:] for cmd in binary.commands], [["--version"]])

    def test_a_help_that_lacks_the_config_flag_fails_after_version_passes(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            binary = FakeBinary((0, GOOD_VERSION), (0, "usage: smlq_sfw\n"))
            status, output = self.run_main(Path(tmp), binary)
        self.assertEqual(status, 1)
        self.assertIn("does not print '--config'", output)
        self.assertEqual(len(binary.commands), 2)


if __name__ == "__main__":
    unittest.main()
