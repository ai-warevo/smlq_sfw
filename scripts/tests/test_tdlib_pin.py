"""Regression checks for scripts/tdlib_pin.py: the four ways to end, the report, and the JSON the workflow reads.

GitHub is replaced by a fake `fetch` that answers the four documents from fixtures and records every URL asked —
the JSON shapes are GitHub's, trimmed to the fields the script reads, and no case makes a live call. Every case
drives `main()` and asserts on the output, the sidecar, the URLs and the exit code.
"""

import contextlib
import importlib.util
import io
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

SCRIPT = Path(__file__).parents[1] / "tdlib_pin.py"
SPEC = importlib.util.spec_from_file_location("tdlib_pin", SCRIPT)
tdlib_pin = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(tdlib_pin)

PIN = "d18edaa2992e9caf2968d44b5fb8bec52ebd1e66"
UPSTREAM = "0123456789abcdef0123456789abcdef01234567"
RECIPE = f'''class TdlibConan(ConanFile):
    name = "tdlib"
    version = "1.8.71"

    def source(self):
        get(
            self,
            "https://github.com/tdlib/td/archive/{PIN}.tar.gz",
            sha256="8b3e5b7f2c81dd2f9db7d57fa4b0ce33f7d5f91311cb3bdaab72875c1c802781",
            strip_root=True,
        )
'''


def commit(sha: str, date: str) -> str:
    """The only part of a `/commits/…` answer the report reads."""
    return json.dumps({"sha": sha, "commit": {"committer": {"date": date}}})


class FakeGitHub:
    """Answers each URL whose `fragment` it holds, and records every URL asked, in order."""

    def __init__(self, **answers: str) -> None:
        self.answers = answers
        self.asked: list[str] = []

    def __call__(self, url: str) -> str:
        self.asked.append(url)
        for fragment, body in self.answers.items():
            if fragment in url:
                return body
        raise OSError(f"no fixture for {url}")


class TdlibPinTests(unittest.TestCase):
    def github(self, pinned: str = PIN, newest: str = UPSTREAM, ahead_by: int = 0, cmake: str | None = None) -> FakeGitHub:
        return FakeGitHub(
            **{
                f"/commits/{pinned}": commit(pinned, "2025-01-06T12:00:00Z"),
                "/commits/master": commit(newest, "2025-02-02T09:30:00Z"),
                "/CMakeLists.txt": cmake or "project(TDLib VERSION 1.8.71 LANGUAGES CXX C)\n",
                "/compare/": json.dumps({"ahead_by": ahead_by}),
            }
        )

    def run_main(self, root: Path, github: FakeGitHub, *argv: str) -> tuple[int, str]:
        out, err = io.StringIO(), io.StringIO()
        with (
            patch.object(tdlib_pin, "ROOT", root),
            patch.object(tdlib_pin, "fetch", github),
            patch.object(tdlib_pin.sys, "argv", ["tdlib_pin.py", *argv]),
            contextlib.redirect_stdout(out),
            contextlib.redirect_stderr(err),
        ):
            status = tdlib_pin.main()
        return status, out.getvalue() + err.getvalue()

    def root(self, tmp: str, recipe: str = RECIPE) -> Path:
        root = Path(tmp)
        (root / "conan" / "recipes" / "tdlib").mkdir(parents=True)
        (root / tdlib_pin.RECIPE).write_text(recipe, encoding="utf-8")
        return root

    def test_a_current_pin_reports_both_versions_and_exits_zero(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            status, output = self.run_main(self.root(tmp), self.github(pinned=PIN, newest=PIN))
        self.assertEqual(status, 0)
        self.assertEqual(
            output,
            "TDLib pin report\n"
            "  pinned:   1.8.71 (d18edaa, 2025-01-06)\n"
            "  upstream: 1.8.71 (d18edaa, 2025-02-02)\n"
            "  behind:   0 commits\n",
        )

    def test_a_stale_pin_without_the_flag_is_only_informational(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            github = self.github(ahead_by=3)
            status, output = self.run_main(self.root(tmp), github)
        self.assertEqual(status, 0)
        self.assertIn("  behind:   3 commits\n", output)
        self.assertIn(f"  compare:  https://github.com/tdlib/td/compare/{PIN}...{UPSTREAM}\n", output)

    def test_a_stale_pin_with_the_flag_exits_one(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            status, _ = self.run_main(self.root(tmp), self.github(ahead_by=3), "--stale-exit")
        self.assertEqual(status, 1)

    def test_the_json_sidecar_carries_the_fields_the_workflow_reads(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "pin.json"
            status, _ = self.run_main(self.root(tmp), self.github(ahead_by=3), "--stale-exit", "--json", str(path))
            answer = json.loads(path.read_text(encoding="utf-8"))
        self.assertEqual(status, 1)
        self.assertEqual(answer["pinned_version"], "1.8.71")
        self.assertEqual((answer["pinned_commit"], answer["pinned_date"]), (PIN, "2025-01-06T12:00:00Z"))
        self.assertEqual((answer["upstream_version"], answer["upstream_commit"]), ("1.8.71", UPSTREAM))
        self.assertEqual(answer["ahead_by"], 3)
        self.assertEqual(answer["compare_url"], f"https://github.com/tdlib/td/compare/{PIN}...{UPSTREAM}")

    def test_the_commits_the_pin_lacks_are_the_compare_ahead_by(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            github = self.github(ahead_by=3)
            self.run_main(self.root(tmp), github)
        self.assertEqual(
            github.asked,
            [
                f"https://api.github.com/repos/tdlib/td/commits/{PIN}",
                "https://api.github.com/repos/tdlib/td/commits/master",
                f"https://raw.githubusercontent.com/tdlib/td/{UPSTREAM}/CMakeLists.txt",
                f"https://api.github.com/repos/tdlib/td/compare/{PIN}...{UPSTREAM}",
            ],
        )

    def test_an_unreachable_api_exits_two_and_never_zero(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            status, output = self.run_main(self.root(tmp), FakeGitHub())
        self.assertEqual(status, 2)
        self.assertTrue(output.startswith("ERROR: "), output)

    def test_a_recipe_that_no_longer_carries_the_pin_exits_two(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            status, output = self.run_main(self.root(tmp, 'class TdlibConan(ConanFile):\n    version = "1.8.71"\n'), self.github())
        self.assertEqual(status, 2)
        self.assertIn("conan/recipes/tdlib/conanfile.py", output)

    def test_an_upstream_cmake_lists_without_a_version_exits_two(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            status, output = self.run_main(self.root(tmp), self.github(cmake="project(TDLib LANGUAGES CXX)\n"))
        self.assertEqual(status, 2)
        self.assertIn("project(TDLib VERSION", output)
